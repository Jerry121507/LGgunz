// Unit tests for LoginFailureTracker.
// Build with -DOGZ_BUILD_TESTS=ON and run through ctest.

#include "LoginFailureTracker.h"

#include <cstdio>
#include <string>

static int Failures = 0;

#define CHECK(Expr)                                                       \
	do {                                                                  \
		if (!(Expr)) {                                                    \
			std::printf("FAILED line %d: %s\n", __LINE__, #Expr);         \
			++Failures;                                                   \
		}                                                                 \
	} while (0)

static LoginFailureTracker::Config MakeConfig(int Max, int64_t Window, int64_t Block)
{
	LoginFailureTracker::Config C;
	C.MaxFailures = Max;
	C.WindowSeconds = Window;
	C.BlockSeconds = Block;
	return C;
}

int main()
{
	// Disabled by default: nothing is ever blocked or stored.
	{
		LoginFailureTracker T;
		CHECK(!T.Enabled());
		for (int i = 0; i < 1000; ++i)
			T.RecordFailure("1.2.3.4", i);
		CHECK(!T.IsBlocked("1.2.3.4", 1000));
		CHECK(T.Size() == 0);
	}

	// A limit of 0, or a window / block of 0, disables the tracker.
	{
		LoginFailureTracker T;
		T.Configure(MakeConfig(0, 100, 100));
		CHECK(!T.Enabled());
		T.Configure(MakeConfig(3, 0, 100));
		CHECK(!T.Enabled());
		T.Configure(MakeConfig(3, 100, 0));
		CHECK(!T.Enabled());
		T.Configure(MakeConfig(-1, 100, 100));
		CHECK(!T.Enabled());
	}

	// Failures inside the window are counted; reaching the limit blocks.
	{
		LoginFailureTracker T;
		T.Configure(MakeConfig(3, 100, 50));
		CHECK(T.Enabled());
		T.RecordFailure("a", 0);
		T.RecordFailure("a", 10);
		CHECK(!T.IsBlocked("a", 10));
		T.RecordFailure("a", 20);
		CHECK(T.IsBlocked("a", 20));
		CHECK(T.IsBlocked("a", 69));
		// The block ends after the configured time and the address may try again.
		CHECK(!T.IsBlocked("a", 70));
		T.RecordFailure("a", 71);
		T.RecordFailure("a", 72);
		CHECK(!T.IsBlocked("a", 72));
		T.RecordFailure("a", 73);
		CHECK(T.IsBlocked("a", 73));
	}

	// Failures older than the window are forgotten.
	{
		LoginFailureTracker T;
		T.Configure(MakeConfig(3, 100, 50));
		T.RecordFailure("a", 0);
		T.RecordFailure("a", 60);
		T.RecordFailure("a", 120);
		CHECK(!T.IsBlocked("a", 120));
		// A failure exactly one window old no longer counts.
		LoginFailureTracker U;
		U.Configure(MakeConfig(2, 100, 50));
		U.RecordFailure("a", 0);
		U.RecordFailure("a", 100);
		CHECK(!U.IsBlocked("a", 100));
		U.RecordFailure("a", 101);
		CHECK(U.IsBlocked("a", 101));
	}

	// More failures while blocked do not extend the block; other addresses are unaffected.
	{
		LoginFailureTracker T;
		T.Configure(MakeConfig(2, 100, 50));
		T.RecordFailure("a", 0);
		T.RecordFailure("a", 1);
		CHECK(T.IsBlocked("a", 2));
		T.RecordFailure("a", 40);
		CHECK(T.IsBlocked("a", 50));
		CHECK(!T.IsBlocked("a", 51));
		CHECK(!T.IsBlocked("b", 2));
	}

	// Checking whether an address is blocked does not create entries.
	{
		LoginFailureTracker T;
		T.Configure(MakeConfig(3, 100, 50));
		for (int i = 0; i < 100; ++i)
			CHECK(!T.IsBlocked("x" + std::to_string(i), 0));
		CHECK(T.Size() == 0);
	}

	// The failure limit is clamped so memory stays bounded.
	{
		LoginFailureTracker T;
		T.Configure(MakeConfig(100000, 100, 50));
		CHECK(T.GetConfig().MaxFailures == LoginFailureTracker::MaxFailuresLimit);
	}

	// The table is bounded; a flood of addresses cannot lift an existing block.
	{
		LoginFailureTracker T;
		T.Configure(MakeConfig(3, 100, 1000));
		T.RecordFailure("victim", 0);
		T.RecordFailure("victim", 0);
		T.RecordFailure("victim", 0);
		CHECK(T.IsBlocked("victim", 1));
		for (size_t i = 0; i < LoginFailureTracker::MaxTrackedAddresses * 2; ++i)
			T.RecordFailure("flood" + std::to_string(i), 1);
		CHECK(T.Size() <= LoginFailureTracker::MaxTrackedAddresses);
		CHECK(T.IsBlocked("victim", 2));
		// Once the old failures expire, room is made for new addresses.
		T.RecordFailure("late", 500);
		CHECK(T.Size() <= LoginFailureTracker::MaxTrackedAddresses);
		T.RecordFailure("late", 501);
		T.RecordFailure("late", 502);
		CHECK(T.IsBlocked("late", 502));
		CHECK(T.IsBlocked("victim", 502));
	}

	// RecordFailure reports exactly the failure that starts a block.
	{
		LoginFailureTracker T;
		CHECK(!T.RecordFailure("a", 0));          // disabled
		T.Configure(MakeConfig(3, 100, 50));
		CHECK(!T.RecordFailure("a", 0));
		CHECK(!T.RecordFailure("a", 1));
		CHECK(T.RecordFailure("a", 2));           // the third failure
		CHECK(!T.RecordFailure("a", 3));          // already blocked
		CHECK(!T.RecordFailure("b", 3));          // another address starts fresh
		// After the block ends the same sequence repeats.
		CHECK(!T.RecordFailure("a", 60));
		CHECK(!T.RecordFailure("a", 61));
		CHECK(T.RecordFailure("a", 62));
	}

	// A clock that moves backwards does not extend a block or keep old failures.
	{
		LoginFailureTracker T;
		T.Configure(MakeConfig(2, 100, 50));
		T.RecordFailure("a", 1000);
		T.RecordFailure("a", 1001);
		CHECK(T.IsBlocked("a", 1002));
		CHECK(!T.IsBlocked("a", 1051));
		// Block recorded, then the clock jumps back an hour.
		T.RecordFailure("b", 5000);
		T.RecordFailure("b", 5001);
		CHECK(T.IsBlocked("b", 1000));
		CHECK(T.IsBlocked("b", 1049));
		CHECK(!T.IsBlocked("b", 1051));
		// Failures from the "future" are dropped.
		T.RecordFailure("c", 9000);
		T.RecordFailure("c", 1000);
		CHECK(!T.IsBlocked("c", 1000));
	}

	if (Failures)
	{
		std::printf("%d check(s) failed\n", Failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
