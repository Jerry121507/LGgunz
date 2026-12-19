// MatchServerWorker.js
// Wraps MatchServer.js to provide Worker functionality and packet bridging.

var Module = {
    // Prevent auto-run if we want to control start, but auto-run is fine.
    // noInitialRun: true, 

    print: function (text) {
        // Forward stdout to main thread
        postMessage({ type: 'stdout', text: text });

        // Check if server is fully ready (Wait for "Match Server Created" log)
        // This ensures MMatchServer instance exists before we try to Connect or send packets.
        if (text.indexOf("Match Server Created") !== -1) {
            if (!Module.hasSentReady) {
                Module.hasSentReady = true;
                // Use setTimeout to avoid re-entrancy issues
                setTimeout(function () {
                    console.log("MatchServer Ready detected via logs. Signalling client.");
                    postMessage({ type: 'ready' });
                }, 10);
            }
        }
    },
    printErr: function (text) {
        // Forward stderr to main thread
        postMessage({ type: 'stderr', text: text });
    },
    onRuntimeInitialized: function () {
        console.log("MatchServer Worker Runtime Initialized");
        // We now wait for the log message to trigger 'ready'
    }
};

// --- NETIO BRIDGE ---
// This allows the WASM server to call back to JS.
// NetIO.cpp expects window.netManager or a similar global.
// In a worker, we use 'self'.
self.netManager = {
    init: function () {
        console.log("LOG: netManager.init called");
    },
    update: function (pNetIO) {
        // No-op for now.
    },
    send: function (handle, packetPtr, size) {
        // console.log("LOG: netManager.send called handle=" + handle + " size=" + size);
        var u8 = Module.HEAPU8.subarray(packetPtr, packetPtr + size);
        var payload = new Uint8Array(u8);

        // Match the format expected by MatchServer.html and our client:
        // { type: 'data', data: payload }
        // We also prepend the protocol byte (1 = TCP) for consistency if needed.
        // But for now, let's just send the raw packet.
        postMessage({ type: 'data', data: payload });
    },
    disconnect: function (handle) {
        console.log("LOG: netManager.disconnect called handle=" + handle);
    }
};

// Emscripten may not pick up 'self.netManager' automatically unless we alias it.
var netManager = self.netManager;

// Load the actual server code
importScripts('MatchServer.js');

// Handle messages from the Main Thread (Client)
onmessage = function (e) {
    var msg = e.data;

    // Handle 'disconnect' signal from client (re-login: reset server state for client 100)
    if (msg && msg.type === 'disconnect') {
        console.log("LOG: MatchServerWorker received 'disconnect' signal. Disconnecting Client 100.");
        if (Module._NetIO_HandleMessage) {
            Module._NetIO_HandleMessage(2, 100, 0, 0); // Simulated Disconnect (type=2)
        }
        return;
    }

    // Handle 'connect' signal from client
    if (msg && msg.type === 'connect') {
        console.log("LOG: MatchServerWorker received 'connect' signal. Simulating NetIO Accept for Client 100.");
        if (Module._NetIO_HandleMessage) {
            Module._NetIO_HandleMessage(0, 100, 0, 0); // Simulated Accept
        }
        return;
    }

    if (msg instanceof Uint8Array || msg instanceof ArrayBuffer || (msg && msg.data)) {
        var u8 = new Uint8Array(msg);

        if (!Module._NetIO_HandleMessage) {
            console.error("MatchServer not ready to receive packets.");
            return;
        }

        // Check packet type by prefix
        var prefix = u8[0];

        if (prefix === 1) {
            // TCP Packet
            var ptr = Module._malloc(u8.length);
            try {
                Module.HEAPU8.set(u8, ptr);
                Module._NetIO_HandleMessage(1, 100, ptr, u8.length);
            } finally {
                Module._free(ptr);
            }
        } else if (prefix === 2) {
            // UDP Packet: [0x02][IP:4][Port:2][Payload...]
            if (u8.length < 7) {
                console.error("UDP packet too short:", u8.length);
                return;
            }

            // Reconstruct as [0x02][Payload] (strip IP/Port header)
            // NetIO_HandleMessage expects [prefix][payload], not [prefix][IP][Port][payload]
            // messageType 1 = "data" (0=connect, 1=data, 2=disconnect)
            var payload = u8.subarray(7); // Skip prefix(1) + IP(4) + Port(2)
            var wasmPacket = new Uint8Array(1 + payload.length);
            wasmPacket[0] = 0x02; // UDP prefix
            wasmPacket.set(payload, 1);

            var ptr = Module._malloc(wasmPacket.length);
            try {
                Module.HEAPU8.set(wasmPacket, ptr);
                Module._NetIO_HandleMessage(1, 100, ptr, wasmPacket.length);
            } finally {
                Module._free(ptr);
            }
        } else {
            console.warn("Unknown packet prefix:", prefix);
        }
    } else {
        console.log("Worker received unknown message:", msg);
    }
};
