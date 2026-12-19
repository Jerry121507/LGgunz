# Manual test: failed password login limit

`ws_limits_e2e.py` only uses plain WebSocket connections. The login paths need a real
client (or a client that speaks the game protocol). Run these against a server with the
limit enabled, for example `MaxFailedPasswordLoginsPerIP=3`, `LoginFailureWindowSeconds=60`
and `LoginFailureBlockSeconds=60`, and watch the server log.

When testing through a reverse proxy, set `TRUSTEDPROXY` to the proxy so that the
addresses below are the real client addresses.

| # | Steps | Expected |
|---|-------|----------|
| 1 | From one address, fail the ID/password login 3 times in a row with a wrong password. | Attempts 1 and 2 get the wrong-password response and the connection stays open. The 3rd gets the same response and the connection is closed shortly after. |
| 2 | Immediately connect again from the same address and try a login, with a correct or wrong password. | The same wrong-password response, then the connection is closed. No database lookup or password verification happens (no "Couldn't find username", no scrypt delay). |
| 3 | From a different address, log in normally. | Works; the other address' block does not matter. |
| 4 | While the first address is blocked, log in with Google and with a stored session. | Both work: only the ID/password login is blocked. Creating an account is not affected either. |
| 5 | Wait for the block time, then log in correctly from the first address. | Works. |
| 6 | Fail with an unknown ID instead of a wrong password. | Counts like a wrong password. |
| 7 | Behind a trusted proxy, fail 3 times with a client behind one forwarded address, then log in from a client behind another. | Only the first forwarded address is blocked. |
| 8 | Set `MaxFailedPasswordLoginsPerIP` without the window or block time. | The server logs a warning at startup and the limit is off. |
| 9 | With `MaxUnauthenticatedConnections` set, open that many connections without logging in, log one of them in, then connect once more. | The login frees the slot, so the new connection is accepted. |
