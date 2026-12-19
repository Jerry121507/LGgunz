#pragma once

// Tracks failed password logins per client address and blocks an address that
// fails too often. State is kept in memory only. Header-only and free of
// server dependencies so it can be unit tested; time is passed in by the caller.

#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>

class LoginFailureTracker
{
public:
	// Upper bounds that keep memory bounded whatever the configuration says.
	static constexpr int MaxFailuresLimit = 100;
	static constexpr size_t MaxTrackedAddresses = 10000;

	struct Config
	{
		int MaxFailures = 0;           // 0 disables the tracker
		int64_t WindowSeconds = 0;     // failures older than this are forgotten
		int64_t BlockSeconds = 0;      // how long an address stays blocked
	};

	void Configure(const Config& NewConfig)
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		Settings = NewConfig;
		if (Settings.MaxFailures > MaxFailuresLimit)
			Settings.MaxFailures = MaxFailuresLimit;
		if (Settings.MaxFailures < 0 || Settings.WindowSeconds <= 0 || Settings.BlockSeconds <= 0)
			Settings.MaxFailures = 0;
		Entries.clear();
		LastPurge = -1;
	}

	// The settings in effect after clamping.
	Config GetConfig() const
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		return Settings;
	}

	bool Enabled() const
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		return Settings.MaxFailures > 0;
	}

	// True while Key is blocked. Does not create entries.
	bool IsBlocked(const std::string& Key, int64_t Now)
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		if (Settings.MaxFailures <= 0)
			return false;
		auto It = Entries.find(Key);
		if (It == Entries.end())
			return false;
		Normalize(It->second, Now);
		if (It->second.BlockedUntil > Now)
			return true;
		// Block expired: forget the address unless it has recent failures.
		Prune(It->second, Now);
		if (It->second.Failures.empty())
			Entries.erase(It);
		return false;
	}

	// Records one failed login. Reaching the limit blocks the address. Returns true
	// only for the failure that started a block.
	bool RecordFailure(const std::string& Key, int64_t Now)
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		if (Settings.MaxFailures <= 0)
			return false;

		auto It = Entries.find(Key);
		if (It == Entries.end())
		{
			if (Entries.size() >= MaxTrackedAddresses)
			{
				// Scanning the table is linear, so do it at most once per second.
				if (Now != LastPurge)
				{
					PurgeExpired(Now);
					LastPurge = Now;
				}
				// Still full: stop tracking new addresses rather than evicting
				// blocked ones, so a flood of addresses cannot lift a block.
				if (Entries.size() >= MaxTrackedAddresses)
					return false;
			}
			It = Entries.emplace(Key, Entry{}).first;
		}

		auto& E = It->second;
		Normalize(E, Now);
		if (E.BlockedUntil > Now)
			return false;

		Prune(E, Now);
		E.Failures.push_back(Now);
		if (static_cast<int>(E.Failures.size()) >= Settings.MaxFailures)
		{
			E.BlockedUntil = Now + Settings.BlockSeconds;
			E.Failures.clear();
			return true;
		}
		return false;
	}

	size_t Size() const
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		return Entries.size();
	}

private:
	struct Entry
	{
		std::deque<int64_t> Failures;
		int64_t BlockedUntil = 0;
	};

	// If the clock moved backwards, do not let old timestamps keep an address blocked
	// or counted for longer than configured.
	void Normalize(Entry& E, int64_t Now) const
	{
		if (E.BlockedUntil > Now + Settings.BlockSeconds)
			E.BlockedUntil = Now + Settings.BlockSeconds;
		while (!E.Failures.empty() && E.Failures.back() > Now)
			E.Failures.pop_back();
	}

	void Prune(Entry& E, int64_t Now) const
	{
		while (!E.Failures.empty() && E.Failures.front() <= Now - Settings.WindowSeconds)
			E.Failures.pop_front();
	}

	// Drops addresses that are neither blocked nor have failures in the window.
	void PurgeExpired(int64_t Now)
	{
		for (auto It = Entries.begin(); It != Entries.end();)
		{
			Prune(It->second, Now);
			if (It->second.BlockedUntil <= Now && It->second.Failures.empty())
				It = Entries.erase(It);
			else
				++It;
		}
	}

	mutable std::mutex Mutex;
	Config Settings;
	std::unordered_map<std::string, Entry> Entries;
	int64_t LastPurge = -1;
};
