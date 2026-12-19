#pragma once

// Tracks connections that have not logged in yet, to cap how many may be open
// at once and how long each may stay open. Header-only and free of server
// dependencies so it can be unit tested; time is passed in by the caller.
//
// A connection is registered when it is accepted and removed when it logs in or
// disconnects. Removing is idempotent, so a connection that is both timed out and
// disconnected is never counted twice. All methods are thread safe.

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

template <typename Value>
class UnauthenticatedConnections
{
public:
	// A limit of 0 means "no limit". With both limits 0 nothing is tracked.
	void Configure(size_t NewMaxConnections, uint64_t NewTimeoutMs)
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		MaxConnections = NewMaxConnections;
		TimeoutMs = NewTimeoutMs;
	}

	bool Enabled() const
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		return MaxConnections > 0 || TimeoutMs > 0;
	}

	// Registers a connection. Returns false, without registering, when the limit
	// on unauthenticated connections is reached.
	bool TryAdd(uintptr_t Handle, uint64_t NowMs)
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		if (MaxConnections == 0 && TimeoutMs == 0)
			return true;
		if (MaxConnections > 0 && Entries.size() >= MaxConnections)
			return false;
		Entries[Handle] = Entry{ Value{}, false, NowMs };
		return true;
	}

	// Attaches what is needed to disconnect the connection later. Entries without
	// a value are not timed out, so a connection is never dropped half set up.
	void SetValue(uintptr_t Handle, const Value& NewValue)
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		auto It = Entries.find(Handle);
		if (It == Entries.end())
			return;
		It->second.Val = NewValue;
		It->second.HasValue = true;
	}

	// Called on login and on disconnect. Returns whether the connection was tracked.
	bool Remove(uintptr_t Handle)
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		return Entries.erase(Handle) > 0;
	}

	// Removes and returns the connections that have been open longer than the timeout.
	// CanExpire is asked about each connection that is due; one for which it returns
	// false stays tracked and is offered again on the next call. A clock that moved
	// backwards never expires anything.
	template <typename Predicate>
	std::vector<std::pair<uintptr_t, Value>> TakeExpired(uint64_t NowMs, Predicate CanExpire)
	{
		std::vector<std::pair<uintptr_t, Value>> Result;
		std::lock_guard<std::mutex> Lock(Mutex);
		if (TimeoutMs == 0)
			return Result;
		for (auto It = Entries.begin(); It != Entries.end();)
		{
			if (It->second.HasValue && NowMs >= It->second.Since &&
				NowMs - It->second.Since >= TimeoutMs && CanExpire(It->second.Val))
			{
				Result.emplace_back(It->first, It->second.Val);
				It = Entries.erase(It);
			}
			else
				++It;
		}
		return Result;
	}

	std::vector<std::pair<uintptr_t, Value>> TakeExpired(uint64_t NowMs)
	{
		return TakeExpired(NowMs, [](const Value&) { return true; });
	}

	size_t Size() const
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		return Entries.size();
	}

private:
	struct Entry
	{
		Value Val;
		bool HasValue;
		uint64_t Since;
	};

	mutable std::mutex Mutex;
	size_t MaxConnections = 0;
	uint64_t TimeoutMs = 0;
	std::unordered_map<uintptr_t, Entry> Entries;
};
