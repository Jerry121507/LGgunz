// Unit tests for ForwardedAddress (client address resolution behind a reverse proxy).
// Build with -DOGZ_BUILD_TESTS=ON and run through ctest.

#include "ForwardedAddress.h"

#include <cstdio>
#include <initializer_list>

using namespace ForwardedAddress;

static int Failures = 0;

#define CHECK(Expr)                                                       \
	do {                                                                  \
		if (!(Expr)) {                                                    \
			std::printf("FAILED line %d: %s\n", __LINE__, #Expr);         \
			++Failures;                                                   \
		}                                                                 \
	} while (0)

static uint32_t Ip(const char* Text)
{
	uint32_t Value = 0;
	if (!ParseIpv4(Text, Value))
		std::printf("test bug: bad address %s\n", Text);
	return Value;
}

static std::vector<Ipv4Net> Nets(std::initializer_list<const char*> Texts)
{
	std::vector<Ipv4Net> Result;
	for (auto Text : Texts)
	{
		Ipv4Net Net;
		if (ParseIpv4Net(Text, Net))
			Result.push_back(Net);
		else
			std::printf("test bug: bad network %s\n", Text);
	}
	return Result;
}

int main()
{
	// Parsing
	uint32_t Value;
	CHECK(ParseIpv4("1.2.3.4", Value) && Value == 0x01020304u);
	CHECK(ParseIpv4("255.255.255.255", Value) && Value == 0xFFFFFFFFu);
	CHECK(!ParseIpv4("", Value));
	CHECK(!ParseIpv4("1.2.3", Value));
	CHECK(!ParseIpv4("1.2.3.4.5", Value));
	CHECK(!ParseIpv4("1.2.3.256", Value));
	CHECK(!ParseIpv4("1.2.3.4 ", Value));
	CHECK(!ParseIpv4("2001:db8::1", Value));
	CHECK(!ParseIpv4("a.b.c.d", Value));

	Ipv4Net Net;
	CHECK(ParseIpv4Net("10.0.0.0/8", Net) && Net.Network == 0x0A000000u && Net.Mask == 0xFF000000u);
	CHECK(ParseIpv4Net("10.1.2.3/8", Net) && Net.Network == 0x0A000000u);
	CHECK(ParseIpv4Net("127.0.0.1", Net) && Net.Mask == 0xFFFFFFFFu);
	CHECK(ParseIpv4Net("0.0.0.0/0", Net) && Net.Mask == 0);
	CHECK(!ParseIpv4Net("10.0.0.0/33", Net));
	CHECK(!ParseIpv4Net("10.0.0.0/", Net));
	CHECK(!ParseIpv4Net("10.0.0.0/x", Net));

	const auto Loopback = Nets({ "127.0.0.1" });
	const uint32_t Peer = Ip("127.0.0.1");

	// A trusted proxy forwarding a client: the client's address is used.
	CHECK(Resolve(Loopback, Peer, "1.2.3.4") == Ip("1.2.3.4"));

	// Not from a trusted proxy: the header is ignored.
	CHECK(Resolve(Loopback, Ip("203.0.113.9"), "1.2.3.4") == Ip("203.0.113.9"));
	CHECK(Resolve(Nets({ "10.0.0.0/8" }), Peer, "1.2.3.4") == Peer);

	// No trusted proxies configured: the header is never read.
	CHECK(Resolve({}, Peer, "1.2.3.4") == Peer);

	// No header: the peer is used.
	CHECK(Resolve(Loopback, Peer, "") == Peer);

	// Entries added by the client on the left are ignored.
	CHECK(Resolve(Loopback, Peer, "198.51.100.9, 1.2.3.4") == Ip("1.2.3.4"));
	CHECK(Resolve(Loopback, Peer, "198.51.100.9,1.2.3.4") == Ip("1.2.3.4"));

	// Chains of trusted proxies are skipped.
	CHECK(Resolve(Loopback, Peer, "1.2.3.4, 127.0.0.1") == Ip("1.2.3.4"));
	const auto Private = Nets({ "127.0.0.1", "10.0.0.0/8" });
	CHECK(Resolve(Private, Peer, "1.2.3.4, 10.0.0.5, 10.0.0.6") == Ip("1.2.3.4"));
	CHECK(Resolve(Private, Ip("10.0.0.6"), "1.2.3.4, 10.0.0.5") == Ip("1.2.3.4"));

	// Only trusted entries: fall back to the peer.
	CHECK(Resolve(Private, Peer, "10.0.0.5") == Peer);

	// An unparsable client entry yields "unknown" instead of a spoofable value.
	CHECK(Resolve(Loopback, Peer, "2001:db8::1") == 0);
	CHECK(Resolve(Loopback, Peer, "1.2.3.4, garbage") == 0);
	CHECK(Resolve(Loopback, Peer, "1.2.3.4,") == 0);

	if (Failures)
	{
		std::printf("%d check(s) failed\n", Failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
