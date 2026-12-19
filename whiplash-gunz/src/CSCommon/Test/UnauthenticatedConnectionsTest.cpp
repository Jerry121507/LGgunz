// Unit tests for UnauthenticatedConnections.
// Build with -DOGZ_BUILD_TESTS=ON and run through ctest.

#include "UnauthenticatedConnections.h"

#include <cstdio>

static int Failures = 0;

#define CHECK(Expr)                                                       \
	do {                                                                  \
		if (!(Expr)) {                                                    \
			std::printf("FAILED line %d: %s\n", __LINE__, #Expr);         \
			++Failures;                                                   \
		}                                                                 \
	} while (0)

int main()
{
	// Default (both limits 0): nothing is limited or tracked.
	{
		UnauthenticatedConnections<int> C;
		CHECK(!C.Enabled());
		for (uintptr_t i = 1; i <= 1000; ++i)
			CHECK(C.TryAdd(i, 0));
		CHECK(C.Size() == 0);
		CHECK(C.TakeExpired(1000000).empty());
	}

	// The cap rejects extra connections; login or disconnect frees a slot.
	{
		UnauthenticatedConnections<int> C;
		C.Configure(2, 0);
		CHECK(C.Enabled());
		CHECK(C.TryAdd(1, 0));
		CHECK(C.TryAdd(2, 0));
		CHECK(!C.TryAdd(3, 0));
		CHECK(C.Size() == 2);
		CHECK(C.Remove(1));      // logged in
		CHECK(C.Size() == 1);
		CHECK(C.TryAdd(3, 0));
		CHECK(C.Remove(2));      // disconnected
		CHECK(C.Size() == 1);
		// Removing twice (login then disconnect) never goes below the real count.
		CHECK(!C.Remove(1));
		CHECK(!C.Remove(2));
		CHECK(C.Size() == 1);
	}

	// A rejected connection is not registered.
	{
		UnauthenticatedConnections<int> C;
		C.Configure(1, 0);
		CHECK(C.TryAdd(1, 0));
		CHECK(!C.TryAdd(2, 0));
		CHECK(!C.Remove(2));
		CHECK(C.Size() == 1);
	}

	// Timeout: connections older than the limit are returned once and removed.
	{
		UnauthenticatedConnections<int> C;
		C.Configure(0, 1000);
		CHECK(C.TryAdd(1, 0));
		C.SetValue(1, 42);
		CHECK(C.TryAdd(2, 500));
		C.SetValue(2, 43);
		CHECK(C.TakeExpired(999).empty());
		auto Expired = C.TakeExpired(1000);
		CHECK(Expired.size() == 1 && Expired[0].first == 1 && Expired[0].second == 42);
		CHECK(C.Size() == 1);
		CHECK(C.TakeExpired(1000).empty());   // not returned twice
		Expired = C.TakeExpired(1500);
		CHECK(Expired.size() == 1 && Expired[0].first == 2 && Expired[0].second == 43);
		CHECK(C.Size() == 0);
	}

	// A connection that logs in before the timeout is never timed out.
	{
		UnauthenticatedConnections<int> C;
		C.Configure(0, 1000);
		CHECK(C.TryAdd(1, 0));
		C.SetValue(1, 7);
		CHECK(C.Remove(1));
		CHECK(C.TakeExpired(5000).empty());
	}

	// A connection that is not fully set up (no value yet) is not timed out.
	{
		UnauthenticatedConnections<int> C;
		C.Configure(0, 1000);
		CHECK(C.TryAdd(1, 0));
		CHECK(C.TakeExpired(5000).empty());
		CHECK(C.Size() == 1);
		C.SetValue(1, 9);
		CHECK(C.TakeExpired(5000).size() == 1);
	}

	// Timeout frees slots under a cap.
	{
		UnauthenticatedConnections<int> C;
		C.Configure(1, 1000);
		CHECK(C.TryAdd(1, 0));
		C.SetValue(1, 1);
		CHECK(!C.TryAdd(2, 10));
		CHECK(C.TakeExpired(1000).size() == 1);
		CHECK(C.TryAdd(2, 1000));
	}

	// A connection the caller cannot disconnect yet stays tracked and is offered again.
	{
		UnauthenticatedConnections<int> C;
		C.Configure(0, 1000);
		CHECK(C.TryAdd(1, 0));
		C.SetValue(1, 5);
		bool Ready = false;
		auto Pred = [&](const int&) { return Ready; };
		CHECK(C.TakeExpired(2000, Pred).empty());
		CHECK(C.Size() == 1);
		Ready = true;
		CHECK(C.TakeExpired(2000, Pred).size() == 1);
		CHECK(C.Size() == 0);
	}

	// A clock that moves backwards does not expire connections.
	{
		UnauthenticatedConnections<int> C;
		C.Configure(0, 1000);
		CHECK(C.TryAdd(1, 5000));
		C.SetValue(1, 5);
		CHECK(C.TakeExpired(100).empty());
		CHECK(C.Size() == 1);
	}

	if (Failures)
	{
		std::printf("%d check(s) failed\n", Failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
