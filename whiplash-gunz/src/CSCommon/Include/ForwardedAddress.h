#pragma once

// Helpers for resolving the address of a client that connects through a reverse
// proxy. All addresses are IPv4 in host byte order (192.168.0.1 == 0xC0A80001).
// Header-only and free of network dependencies so it can be unit tested.

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace ForwardedAddress {

struct Ipv4Net
{
	uint32_t Network;
	uint32_t Mask;
};

// Strict dotted quad: exactly four decimal numbers 0-255, nothing else.
inline bool ParseIpv4(const std::string& Text, uint32_t& Out)
{
	uint32_t Result = 0;
	size_t Pos = 0;
	for (int Part = 0; Part < 4; ++Part)
	{
		size_t Start = Pos;
		uint32_t Value = 0;
		while (Pos < Text.size() && Text[Pos] >= '0' && Text[Pos] <= '9')
		{
			Value = Value * 10 + static_cast<uint32_t>(Text[Pos] - '0');
			if (Value > 255)
				return false;
			++Pos;
		}
		if (Pos == Start)
			return false;
		Result = (Result << 8) | Value;
		if (Part < 3)
		{
			if (Pos >= Text.size() || Text[Pos] != '.')
				return false;
			++Pos;
		}
	}
	if (Pos != Text.size())
		return false;
	Out = Result;
	return true;
}

// Parses "a.b.c.d" or "a.b.c.d/len".
inline bool ParseIpv4Net(const std::string& Text, Ipv4Net& Out)
{
	auto Slash = Text.find('/');
	uint32_t Address;
	if (!ParseIpv4(Text.substr(0, Slash), Address))
		return false;

	int Prefix = 32;
	if (Slash != std::string::npos)
	{
		auto LenText = Text.substr(Slash + 1);
		char* End = nullptr;
		long Len = std::strtol(LenText.c_str(), &End, 10);
		if (LenText.empty() || *End != '\0' || Len < 0 || Len > 32)
			return false;
		Prefix = static_cast<int>(Len);
	}

	Out.Mask = (Prefix == 0) ? 0u : (0xFFFFFFFFu << (32 - Prefix));
	Out.Network = Address & Out.Mask;
	return true;
}

inline bool IsTrusted(const std::vector<Ipv4Net>& Trusted, uint32_t Ip)
{
	for (auto& Net : Trusted)
		if ((Ip & Net.Mask) == Net.Network)
			return true;
	return false;
}

inline std::string Trim(const std::string& S)
{
	auto B = S.find_first_not_of(" \t");
	if (B == std::string::npos)
		return "";
	auto E = S.find_last_not_of(" \t");
	return S.substr(B, E - B + 1);
}

// Returns the address of the real client.
//
// The header is only consulted when the TCP peer is a trusted proxy, so a client
// that connects directly cannot spoof its address by sending the header itself.
// For a comma separated list the entries are read from the right and trusted
// proxies are skipped; entries further left are client-controlled and ignored.
// An unparsable entry (for example an IPv6 address) yields 0, meaning "unknown".
inline uint32_t Resolve(const std::vector<Ipv4Net>& Trusted, uint32_t PeerIp,
	const std::string& HeaderValue)
{
	if (Trusted.empty() || !IsTrusted(Trusted, PeerIp) || HeaderValue.empty())
		return PeerIp;

	std::vector<std::string> Entries;
	size_t Start = 0;
	while (Start <= HeaderValue.size())
	{
		auto Comma = HeaderValue.find(',', Start);
		if (Comma == std::string::npos)
			Comma = HeaderValue.size();
		Entries.push_back(Trim(HeaderValue.substr(Start, Comma - Start)));
		Start = Comma + 1;
	}

	for (auto It = Entries.rbegin(); It != Entries.rend(); ++It)
	{
		uint32_t Ip;
		if (!ParseIpv4(*It, Ip))
			return 0;
		if (!IsTrusted(Trusted, Ip))
			return Ip;
	}

	return PeerIp;
}

} // namespace ForwardedAddress
