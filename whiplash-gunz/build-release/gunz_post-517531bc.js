// managers_post.js — GunZ WASM JavaScript Manager Classes
//
// This file is compiled by Closure Compiler (--closure 1) together with the
// Emscripten-generated glue code via --post-js.  All EM_JS / EM_ASM bodies
// that reference window.overlayManager / window.netManager / window.audioManager
// are also compiled in the same Closure unit, so property renames are consistent.
//
// IMPORTANT: Access rules for Closure safety:
//   - Module properties from EXPORTED_FUNCTIONS / EXPORTED_RUNTIME_METHODS
//     must use bracket notation (Module['_malloc']) so Closure does NOT rename them.
//   - Symbols defined in the shell HTML (outside Closure scope) must also use
//     bracket notation when accessed from here (window['gunzFetchLocal']).
//   - window.overlayManager / window.netManager / window.audioManager CAN use
//     dot notation; Closure renames them, but renames EM_JS/EM_ASM call sites
//     identically within the same compilation unit.

// ── Persistent Text Overlay Manager ──────────────────────────────────────────

class TextOverlayManager {
    constructor() {
        this.container = document.getElementById('canvas-container');
        this.overlays = new Map(); // pointer -> element
        this.syncedThisFrame = new Set();
    }

    beginSync() {
        this.syncedThisFrame.clear();
    }

    syncWidget(ptr, x, y, w, h, text, isPassword, isFocus, logicalW, logicalH) {
        let el = this.overlays.get(ptr);
        var canvas = document.getElementById('canvas');
        if (!canvas) return;

        // Scale from game's logical resolution to CSS pixel coordinates
        var rect = canvas.getBoundingClientRect();
        var scaleX = rect.width / logicalW;
        var scaleY = rect.height / logicalH;

        if (!el) {
            el = document.createElement('input');
            el.type = isPassword ? 'password' : 'text';
            el.className = 'text-overlay-item';
            el.autocomplete = 'off';
            el.spellcheck = false;

            el.addEventListener('input', () => {
                if (typeof Module !== 'undefined' && Module['ccall']) {
                    Module['ccall']('UpdateTextInputForWidget', null, ['number', 'string'], [ptr, el.value]);
                }
            });

            el.addEventListener('focus', () => { window.textInputActive = true; });
            el.addEventListener('blur', () => { window.textInputActive = false; });

            this.container.appendChild(el);
            this.overlays.set(ptr, el);
        }

        // Update properties
        el.style.display = 'block';
        el.style.left = (x * scaleX) + 'px';
        el.style.top = (y * scaleY) + 'px';
        el.style.width = (w * scaleX) + 'px';
        el.style.height = (h * scaleY) + 'px';
        // Base font is 13px at the original 1024x768 display. Scale by height
        // to match the native UI font path and avoid oversized text on wide
        // aspect ratios, where horizontal and vertical widget scales differ.
        el.style.fontSize = Math.max(10, Math.round(13 * rect.height / 768)) + 'px';

        // Only update value if it has actually changed and NOT focused (to avoid jitter)
        if (el.value !== text && document.activeElement !== el) {
            el.value = text;
        }

        if (isFocus && document.activeElement !== el) {
            el.focus();
        }

        this.syncedThisFrame.add(ptr);
    }

    endSync() {
        // Cleanup widgets that were not seen this frame
        for (let [ptr, el] of this.overlays) {
            if (!this.syncedThisFrame.has(ptr)) {
                el.remove();
                this.overlays.delete(ptr);
            }
        }
    }
}

window.overlayManager = new TextOverlayManager();

// ── WebSocket Network Manager for NetIO Shim ─────────────────────────────────

class WebSocketNetManager {
    constructor() {
        this.connections = new Map(); // handle -> WebSocket
        this.eventQueues = new Map(); // netIoPtr -> array of events
        this.udpQueue = []; // Queue for outgoing UDP packets while connecting
        this.globalEventQueue = []; // For events not tied to a specific NetIO (like UDP Recv)
    }

    getQueue(netIoPtr) {
        if (!this.eventQueues.has(netIoPtr)) {
            this.eventQueues.set(netIoPtr, []);
        }
        return this.eventQueues.get(netIoPtr);
    }

    init() {
        console.log("WebSocketNetManager initialized");
    }

    destroy() {
        for (let ws of this.connections.values()) {
            ws.close();
        }
        this.connections.clear();
        this.eventQueues.clear();
        this.globalEventQueue = [];
    }

    connect(netIoPtr, ip, port, handle) {
        let ipStr = ip;
        if (!ip || ip === "0" || ip === "0.0.0.0") {
            ipStr = "127.0.0.1";
        }

        console.log(`[WS] Connect Request: ${ipStr}:${port} (handle: ${handle}, netIoPtr: ${netIoPtr})`);

        // Use ws_server query parameter if server_mode=websocket was specified,
        // otherwise fall back to the default proxy URL built from the game IP.
        const configuredServer = window['GUNZ_WS_SERVER'];
        const defaultProxyUrl = `ws://${ipStr}:6032/`;
        const proxyUrl = configuredServer || defaultProxyUrl;
        console.log(`[WS] Tunneling via proxy: ${proxyUrl}` + (configuredServer ? ' (from query param)' : ' (default)'));

        try {
            const ws = new WebSocket(proxyUrl);
            ws.binaryType = 'arraybuffer';

            this.connections.set(handle, ws);

            ws.onopen = () => {
                console.log(`WebSocket opened: ${proxyUrl}`);
                this.getQueue(netIoPtr).push({ op: 2, handle: handle }); // IOOperation::Connect = 2

                if (ws._tcpQueue && ws._tcpQueue.length > 0) {
                    console.log(`[WS Out] TCP: Flushing ${ws._tcpQueue.length} queued packets for handle ${handle}`);
                    while (ws._tcpQueue.length > 0) {
                        const packet = ws._tcpQueue.shift();
                        // Packets are already prefixed from C++ side
                        ws.send(packet);
                    }
                }

                if (this.udpQueue.length > 0) {
                    console.log(`[UDP] Flushing ${this.udpQueue.length} queued packets.`);
                    // sendUDP queues a packet again while the first connection is still CONNECTING (this one
                    // can be a later connection that opened first): flush a snapshot, never the live queue,
                    // or this loop never ends and blocks the event loop.
                    const pending = this.udpQueue;
                    this.udpQueue = [];
                    for (const pkt of pending) {
                        this.sendUDP(pkt.ip, pkt.port, pkt.data, pkt.data.length, true);
                    }
                }
            };

            ws.onmessage = (event) => {
                if (event.data instanceof ArrayBuffer) {
                    const data = new Uint8Array(event.data);
                    if (data.length < 1) return;

                    const type = data[0];
                    if (type === 1) { // TCP
                        // Pass the WHOLE data (includes prefix 0x01)
                        // Stripping is now handled in C++ (NetIO.cpp)
                        const queue = this.getQueue(netIoPtr);
                        // console.log(`[WS In] TCP: handle ${handle}, ${data.length} bytes. Pushing to queue for NetIO ${netIoPtr}`);
                        queue.push({ op: 4, handle: handle, data: data }); // IOOperation::Read = 4
                    } else if (type === 2) { // UDP
                        if (data.length < 7) return;

                        const ip0 = data[1];
                        const ip1 = data[2];
                        const ip2 = data[3];
                        const ip3 = data[4];
                        const ip = ip0 | (ip1 << 8) | (ip2 << 16) | (ip3 << 24);

                        const port = data[5] | (data[6] << 8);
                        const payload = data.subarray(7);
                        // console.log(`[WS In] UDP: From ${ip0}.${ip1}.${ip2}.${ip3}:${port}, ${payload.length} bytes`);

                        this.globalEventQueue.push({ op: 5, ip: ip, port: port, data: payload }); // UDP Recv
                    }
                }
            };

            ws.onclose = () => {
                console.log(`WebSocket closed: ${proxyUrl}`);
                this.getQueue(netIoPtr).push({ op: 3, handle: handle }); // IOOperation::Disconnect = 3
                this.connections.delete(handle);
            };

            ws.onerror = (error) => {
                console.error(`WebSocket error: ${proxyUrl}`, error);
                this.getQueue(netIoPtr).push({ op: 3, handle: handle });
            };

        } catch (e) {
            console.error("Failed to create WebSocket:", e);
        }
    }

    send(handle, buffer, size) {
        const ws = this.connections.get(handle);
        if (!ws) {
            console.warn(`[WS Out] TCP: FAILED, handle ${handle} not found. Requested ${size} bytes`);
            return;
        }

        // Data is already prefixed with 0x01 from C++ side
        const packet = new Uint8Array(buffer, 0, size);

        if (ws.readyState === WebSocket.OPEN) {
            // console.log(`[WS Out] TCP: handle ${handle}, ${size} bytes (pre-prefixed)`);
            ws.send(packet);
        } else if (ws.readyState === WebSocket.CONNECTING) {
            if (!ws._tcpQueue) ws._tcpQueue = [];
            ws._tcpQueue.push(new Uint8Array(packet)); // Copy the packet
            console.log(`[WS Out] TCP: Queued packet for handle ${handle}`);
        }
    }

    sendUDP(ip, port, buffer, size) {
        // Data is already prefixed with 0x02 from C++ side
        const prefixedPayload = new Uint8Array(buffer, 0, size);

        if (this.connections.size > 0) {
            const ws = this.connections.values().next().value;
            if (ws && ws.readyState === WebSocket.OPEN) {
                const ip0 = ip & 0xFF;
                const ip1 = (ip >> 8) & 0xFF;
                const ip2 = (ip >> 16) & 0xFF;
                const ip3 = (ip >> 24) & 0xFF;
                // console.log(`[WS Out] UDP: To ${ip0}.${ip1}.${ip2}.${ip3}:${port}, ${size} bytes (pre-prefixed)`);

                // Format: [prefix=0x02 from C++][ip4][port2][payload...]
                // We need to insert IP and port after the prefix
                const packet = new Uint8Array(1 + 4 + 2 + (size - 1)); // 1 for prefix + 6 for ip/port + payload-minus-prefix
                packet[0] = prefixedPayload[0]; // Copy prefix (0x02)
                packet[1] = ip0;
                packet[2] = ip1;
                packet[3] = ip2;
                packet[4] = ip3;
                packet[5] = port & 0xFF;
                packet[6] = (port >> 8) & 0xFF;
                packet.set(prefixedPayload.subarray(1), 7); // Copy payload (skip prefix)
                ws.send(packet);
            } else if (ws && ws.readyState === WebSocket.CONNECTING) {
                console.log(`[WS Out] UDP: Socket CONNECTING, queuing packet to ${ip}:${port}`);
                this.udpQueue.push({ ip: ip, port: port, data: prefixedPayload });
            }
        } else {
            console.warn(`[WS Out] UDP: FAILED, no connection for ${ip}:${port}`);
        }
    }

    disconnect(handle) {
        const ws = this.connections.get(handle);
        if (ws) {
            ws.close();
            this.connections.delete(handle);
        }
    }

    update(netIoPtr) {
        if (!this.updateTrace) this.updateTrace = 0;
        // if ((this.updateTrace++) < 100) console.log("JS Update: " + netIoPtr);

        // Process UDP packets globally (any socket update can drive this)
        while (this.globalEventQueue.length > 0) {
            const ev = this.globalEventQueue.shift();
            if (ev.op === 5 && Module['_WasmNet_OnRecvUDP']) {
                const nSize = ev.data.length;
                const pData = Module['_malloc'](nSize);
                Module['HEAPU8'].set(ev.data, pData);
                Module['_WasmNet_OnRecvUDP'](ev.ip, ev.port, pData, nSize);
                Module['_free'](pData);
            }
        }

        // Process TCP events for THIS specific NetIO
        const queue = this.getQueue(netIoPtr);
        // console.log(`[WS Debug] Updating NetIO ${netIoPtr}, Queue length: ${queue.length}`);
        // if (queue.length > 0) console.log(`[WS Debug] Updating NetIO ${netIoPtr}, Queue length: ${queue.length}`);

        while (queue.length > 0) {
            const ev = queue.shift();
            if (ev.op === 4) { // TCP Read
                const nSize = ev.data.length;
                const pData = Module['_malloc'](nSize);
                // console.log(`[WS Debug] Malloc ${nSize} bytes -> 0x${pData.toString(16)}`);
                if (pData === 0) console.error("Malloc failed!");
                Module['HEAPU8'].set(ev.data, pData);
                Module['_WasmNet_OnRead'](netIoPtr, ev.handle, pData, nSize);
                Module['_free'](pData);
            } else {
                Module['_WasmNet_OnEvent'](netIoPtr, ev.op, ev.handle);
            }
        }
    }
}

window.netManager = new WebSocketNetManager();

// ── Web Audio Manager for Sound Engine ───────────────────────────────────────

class WebAudioManager {
    constructor() {
        this.ctx = null;        // AudioContext (lazy init for autoplay policy)
        this.buffers = new Map();   // bufferId -> AudioBuffer (decoded)
        this.pending = new Map();   // bufferId -> Uint8Array (awaiting decode)
        this.streams = new Map();   // streamId -> AudioBuffer (decoded BGM)
        this.channels = new Map();  // channelId -> {source, gain, panner}
        this.nextChannelId = 1;

        this.masterGain = null;     // Effect master gain
        this.musicGain = null;      // Music gain
        this.musicSource = null;    // Current BGM source node
        this.musicChannelId = -1;

        this._currentStreamId = -1;
        this._pendingStreamId = -1;
        this._pendingStreamLoop = true;
        this._shouldBePlaying = false;
        this._currentLoopMode = true;
        this._playingStreamId = -1;     // stream ID currently playing (idempotency guard)
        this._effectMuted = false;
        this._musicMuted = false;

        // Native GunZ (FMOD software mixer) does plain amplitude panning. 'HRTF' applies
        // head-related filtering that dulls the high end and adds a muffled timbre, so use
        // 'equalpower' for parity. Can be switched at runtime for comparison:
        //   audioManager.panningModel = 'HRTF'
        this.panningModel = 'equalpower';
        this._decodeFailCount = 0;
    }

    ensureContext() {
        if (this.ctx) {
            if (this.ctx.state === 'suspended') this.ctx.resume();
            return;
        }
        try {
            this.ctx = new (window.AudioContext || window.webkitAudioContext)();
            this.masterGain = this.ctx.createGain();
            this.masterGain.connect(this.ctx.destination);
            this.musicGain = this.ctx.createGain();
            this.musicGain.connect(this.ctx.destination);
            console.log('[Audio] AudioContext created, sampleRate=' + this.ctx.sampleRate);

            // Resume on user interaction (autoplay policy).
            // Listen on document so login-form clicks (HTML overlays) also unlock audio.
            var self = this;
            // Try to play BGM after AudioContext is successfully resumed.
            // Chrome does not reliably auto-play a BufferSourceNode whose
            // start() was called while the context was suspended — always
            // restart the source after any successful resume.
            var tryRestartBGM = function(reason) {
                if (self._shouldBePlaying
                        && self._currentStreamId !== -1
                        && self.streams.has(self._currentStreamId)) {
                    console.log('[Audio] Restarting BGM after resume (' + reason + '), state=' + self.ctx.state);
                    self._doPlayStream(self._currentStreamId, self._currentLoopMode);
                }
            };

            // User-gesture unlock (autoplay policy)
            var resumeFn = function() {
                if (!self.ctx || self.ctx.state !== 'suspended') return;
                self.ctx.resume().then(function() {
                    console.log('[Audio] AudioContext resumed via user gesture, state=' + self.ctx.state);
                    tryRestartBGM('user-gesture');
                });
            };
            document.addEventListener('click',     resumeFn, { passive: true });
            document.addEventListener('keydown',   resumeFn, { passive: true });
            document.addEventListener('mousedown', resumeFn, { passive: true });
            document.addEventListener('touchend',  resumeFn, { passive: true });

            // Chrome re-suspends the AudioContext when a tab comes back to the
            // foreground (re-applies autoplay policy). Resume it on visibilitychange.
            document.addEventListener('visibilitychange', function() {
                if (!self.ctx) return;
                console.log('[Audio] visibilitychange: hidden=' + document.hidden + ' ctx.state=' + self.ctx.state);
                if (!document.hidden && self.ctx.state === 'suspended') {
                    self.ctx.resume().then(function() {
                        console.log('[Audio] AudioContext resumed via visibilitychange, state=' + self.ctx.state);
                        tryRestartBGM('visibilitychange');
                    });
                }
            });
        } catch (e) {
            console.error('[Audio] Failed to create AudioContext:', e);
        }
    }

    registerBuffer(bufferId, data) {
        if (!this.ctx) this.ensureContext();
        var self = this;

        // Store raw data while decoding
        this.pending.set(bufferId, data);

        this.ctx.decodeAudioData(data.buffer.slice(data.byteOffset, data.byteOffset + data.byteLength))
            .then(function(audioBuffer) {
                self.buffers.set(bufferId, audioBuffer);
                self.pending.delete(bufferId);
            })
            .catch(function(err) {
                // Not all WAVs may decode correctly - log the first few but don't spam
                self.pending.delete(bufferId);
                if (self._decodeFailCount++ < 10) {
                    console.warn('[Audio] decodeAudioData failed for buffer ' + bufferId + ': ' + (err && err.message ? err.message : err));
                }
            });
    }

    registerStream(streamId, data) {
        if (!this.ctx) this.ensureContext();
        var self = this;

        this.ctx.decodeAudioData(data.buffer.slice(data.byteOffset, data.byteOffset + data.byteLength))
            .then(function(audioBuffer) {
                self._onStreamReady(streamId, audioBuffer);
                console.log('[Audio] Stream ' + streamId + ' decoded from VFS: ' + audioBuffer.duration.toFixed(1) + 's');
            })
            .catch(function(err) {
                console.warn('[Audio] Stream ' + streamId + ' VFS decode failed:', err.message);
            });
    }

    // On-demand: fetch OGG from the local package.
    // fullUrl is the local URL constructed in C++ (GUNZ_ASSET_BASE_URL + filePath).
    loadStreamFromUrl(streamId, fullUrl) {
        if (!this.ctx) this.ensureContext();
        var self = this;
        // encodeURI: encodes spaces as %20 while leaving slashes and parentheses intact.
        var url = encodeURI(fullUrl);

        console.log('[Audio] Fetching BGM: ' + url);
        window['gunzFetchLocal'](url)
            .then(function(arrayBuffer) {
                return self.ctx.decodeAudioData(arrayBuffer);
            })
            .then(function(audioBuffer) {
                self._onStreamReady(streamId, audioBuffer);
                console.log('[Audio] Stream ' + streamId + ' decoded from local storage: ' + audioBuffer.duration.toFixed(1) + 's');
            })
            .catch(function(err) {
                console.warn('[Audio] BGM fetch/decode failed for ' + fullUrl + ': ' + err);
            });
    }

    // Called when a stream is ready to play (from either VFS or local path)
    _onStreamReady(streamId, audioBuffer) {
        this.streams.set(streamId, audioBuffer);
        // If playStream() was already called while we were loading, play now
        if (this._pendingStreamId === streamId) {
            this._doPlayStream(streamId, this._pendingStreamLoop);
            this._pendingStreamId = -1;
        }
    }

    // minDist is the per-sample FMOD min distance (effect.xml MINDISTANCE, ambient zone
    // radius), used as the panner's refDistance. The 'inverse' model ignores maxDistance.
    play(bufferId, is3D, x, y, z, vol, priority, loop, minDist) {
        if (!this.ctx || !this.buffers.has(bufferId)) return -1;

        var channelId = this.nextChannelId++;
        var source = this.ctx.createBufferSource();
        source.buffer = this.buffers.get(bufferId);
        source.loop = (loop !== 0);

        var gain = this.ctx.createGain();
        gain.gain.value = Math.min(vol / 255.0, 1.0);

        var channel = { source: source, gain: gain, panner: null };

        if (is3D) {
            var refDistance = (minDist > 0) ? minDist : 300;
            var panner = this.ctx.createPanner();
            panner.panningModel = this.panningModel;
            panner.distanceModel = 'inverse';
            panner.refDistance = refDistance;
            panner.maxDistance = Math.max(4000, refDistance);
            panner.rolloffFactor = 3.0;
            // GunZ -> Web Audio axes, see setListenerPosition()
            panner.positionX.value = -x;
            panner.positionY.value = z;
            panner.positionZ.value = -y;
            source.connect(gain);
            gain.connect(panner);
            panner.connect(this.masterGain);
            channel.panner = panner;
        } else {
            source.connect(gain);
            gain.connect(this.masterGain);
        }

        this.channels.set(channelId, channel);

        var self = this;
        source.onended = function() {
            self.channels.delete(channelId);
        };

        source.start();
        return channelId;
    }

    stopChannel(channelId) {
        var ch = this.channels.get(channelId);
        if (ch) {
            try { ch.source.stop(); } catch (e) {}
            this.channels.delete(channelId);
        }
    }

    // Per-channel override of the 3D min distance (FSOUND_3D_SetMinMaxDistance on a channel).
    setChannelDistance(channelId, minDist) {
        var ch = this.channels.get(channelId);
        if (ch && ch.panner && minDist > 0) {
            ch.panner.refDistance = minDist;
            ch.panner.maxDistance = Math.max(4000, minDist);
        }
    }

    setChannelVolume(channelId, vol) {
        var ch = this.channels.get(channelId);
        if (ch) {
            ch.gain.gain.value = Math.min(vol / 255.0, 1.0);
        }
    }

    playStream(loop) {
        if (!this.ctx) return;
        var streamId = this._currentStreamId;
        if (!this.streams.has(streamId)) {
            // Still decoding/fetching - mark as pending; _onStreamReady will play it
            this._pendingStreamId = streamId;
            this._pendingStreamLoop = loop;
            return;
        }
        this._pendingStreamId = -1;
        // Guard: don't restart if already playing this stream (mirrors FMOD behavior).
        // PlayMusic() is called every frame from game code; only (re)start when
        // the stream actually changes or playback has stopped.
        if (this._shouldBePlaying && this.musicSource &&
                this._playingStreamId === streamId) {
            return;
        }
        this._doPlayStream(streamId, loop);
    }

    _doPlayStream(streamId, loop) {
        this.stopStream();
        var source = this.ctx.createBufferSource();
        source.buffer = this.streams.get(streamId);
        source.loop = (loop !== 0);
        source.connect(this.musicGain);

        // Track state for resume-guard and idempotency guard
        this._shouldBePlaying = true;
        this._currentLoopMode = loop;
        this._playingStreamId = streamId;

        var self = this;
        source.onended = function() {
            if (!source.loop) {
                self.musicSource = null;
                self._shouldBePlaying = false;
                self._playingStreamId = -1;
                // Trigger C++ music end callback
                if (typeof Module !== 'undefined' && Module['_WasmAudio_OnMusicEnd']) {
                    Module['_WasmAudio_OnMusicEnd']();
                }
            }
        };

        source.start();
        this.musicSource = source;
        console.log('[Audio] BGM started: stream=' + streamId + ' loop=' + loop + ' ctx.state=' + self.ctx.state);
    }

    stopStream() {
        this._pendingStreamId = -1;
        this._shouldBePlaying = false;
        if (this.musicSource) {
            console.log('[Audio] stopStream: stopping existing source');
            try { this.musicSource.onended = null; this.musicSource.stop(); } catch (e) {}
            this.musicSource = null;
        }
    }

    setListenerPosition(px, py, pz, fx, fy, fz, ux, uy, uz) {
        if (!this.ctx || !this.ctx.listener) return;
        // AudioParam.value throws a TypeError on non-finite values.
        if (!isFinite(px + py + pz + fx + fy + fz + ux + uy + uz)) return;
        var listener = this.ctx.listener;
        // GunZ coords -> Web Audio coords: (x, y, z) -> (-x, z, -y).
        // GunZ renders with a D3D left-handed view (screen right = Up x Dir) and the native
        // FMOD path (also left-handed) takes raw world coords, so a source on the screen's
        // right is heard on the right. Web Audio is right-handed (right = forward x up); a
        // plain Y-up/Z-back swap (x, z, -y) mirrors left/right, hence the negated X.
        if (listener.positionX) {
            listener.positionX.value = -px;
            listener.positionY.value = pz;
            listener.positionZ.value = -py;
            listener.forwardX.value = -fx;
            listener.forwardY.value = fz;
            listener.forwardZ.value = -fy;
            listener.upX.value = -ux;
            listener.upY.value = uz;
            listener.upZ.value = -uy;
        } else {
            // Fallback for older browsers
            listener.setPosition(-px, pz, -py);
            listener.setOrientation(-fx, fz, -fy, -ux, uz, -uy);
        }
    }

    setEffectVolume(vol) {
        if (this.masterGain) {
            this.masterGain.gain.value = Math.min(vol / 255.0, 1.0);
        }
    }

    setMusicVolume(vol) {
        if (this.musicGain) {
            this.musicGain.gain.value = Math.min(vol / 255.0, 1.0);
        }
    }

    stopAllEffects() {
        for (var [id, ch] of this.channels) {
            try { ch.source.stop(); } catch (e) {}
        }
        this.channels.clear();
    }

    destroyAll() {
        this.stopAllEffects();
        this.stopStream();
        this.buffers.clear();
        this.pending.clear();
        this.streams.clear();
        if (this.ctx) {
            this.ctx.close();
            this.ctx = null;
        }
    }
}

window.audioManager = new WebAudioManager();

(function () {
    'use strict';

    var FEATURE_ROOT_ID = 'gunz-daily-bounty-root';
    var DEFAULT_DISCORD_URL = 'https://discord.gg/zyRWYfDVG9';
    var JEWEL_ASSET_PATH = 'https://gunz.sigr.io/images/purple-jewel.png';
    var FULL_PANEL_DISMISS_MS = 18000;
    var COMPACT_BADGE_DISMISS_MS = 12000;
    var MOBILE_PANEL_DISMISS_MS = 18000;
    var dismissTimer = null;

    function getHost() {
        return document.body;
    }

    function cleanText(value) {
        if (value === null || typeof value === 'undefined') return '';
        return String(value).replace(/\s+/g, ' ').trim();
    }

    function createRoot() {
        var root = document.getElementById(FEATURE_ROOT_ID);
        if (root) return root;

        root = document.createElement('div');
        root.id = FEATURE_ROOT_ID;
        root.className = 'gunz-daily-bounty-root';
        root.setAttribute('aria-live', 'polite');
        root.setAttribute('aria-atomic', 'true');
        getHost().appendChild(root);
        return root;
    }

    function copyToClipboard(text, copiedEl) {
        if (!text) return;

        var done = function () {
            if (!copiedEl) return;
            copiedEl.textContent = 'Copied';
            copiedEl.classList.add('is-visible');
            window.setTimeout(function () {
                copiedEl.classList.remove('is-visible');
            }, 1400);
        };

        if (navigator.clipboard && navigator.clipboard.writeText) {
            navigator.clipboard.writeText(text).then(done).catch(function () {
                fallbackCopy(text);
                done();
            });
            return;
        }

        fallbackCopy(text);
        done();
    }

    function fallbackCopy(text) {
        var input = document.createElement('textarea');
        input.value = text;
        input.setAttribute('readonly', 'readonly');
        input.style.position = 'fixed';
        input.style.left = '-9999px';
        document.body.appendChild(input);
        input.select();
        try {
            document.execCommand('copy');
        } catch (e) {
            console.warn('[DailyBounty] Copy failed:', e);
        }
        document.body.removeChild(input);
    }

    function removeCurrent() {
        var root = document.getElementById(FEATURE_ROOT_ID);
        if (!root) return;
        root.classList.remove('is-showing');
        if (dismissTimer) {
            window.clearTimeout(dismissTimer);
            dismissTimer = null;
        }
        window.setTimeout(function () {
            if (root && !root.classList.contains('is-showing')) {
                root.textContent = '';
            }
        }, 240);
    }

    function openDiscord(discordUrl) {
        var url = cleanText(discordUrl) || DEFAULT_DISCORD_URL;
        window.open(url, '_blank', 'noopener,noreferrer');
    }

    function isCompactViewport() {
        var hasMatchMedia = typeof window.matchMedia === 'function';
        var veryNarrow = hasMatchMedia && window.matchMedia('(max-width: 500px)').matches;
        var narrow = hasMatchMedia && window.matchMedia('(max-width: 720px)').matches;
        var coarse = hasMatchMedia && window.matchMedia('(pointer: coarse)').matches;
        var noHover = hasMatchMedia && window.matchMedia('(hover: none)').matches;
        var shortScreen = window.innerHeight > 0 && window.innerHeight < 520;

        return veryNarrow || (narrow && (coarse || noHover)) || shortScreen;
    }

    function scheduleDismiss(delayMs) {
        if (dismissTimer) window.clearTimeout(dismissTimer);
        dismissTimer = window.setTimeout(removeCurrent, delayMs);
    }

    function createClaimHint() {
        var hint = document.createElement('div');
        hint.className = 'gunz-daily-bounty-hint';
        hint.textContent = 'Use /claim in Discord with this code.';
        return hint;
    }

    function isBoostTicket(info) {
        return !!info && info.kind === 1 && info.boostPercent > 0;
    }

    function formatMinutes(minutes) {
        if (minutes >= 60 && minutes % 60 === 0) {
            var hours = minutes / 60;
            return hours + (hours === 1 ? ' hour' : ' hours');
        }
        return minutes + ' min';
    }

    function getTitleText(info) {
        return isBoostTicket(info) ? 'XP Boost ticket unlocked' : 'Reward code unlocked';
    }

    function getCompactLabelText(info) {
        return isBoostTicket(info) ? 'XP Boost +' + info.boostPercent + '%' : 'Daily Bounty';
    }

    // Only boost days get a reward line; BP days keep the original layout.
    function createRewardLine(info) {
        if (!isBoostTicket(info)) return null;

        var reward = document.createElement('div');
        reward.className = 'gunz-daily-bounty-reward';
        reward.textContent = 'XP +' + info.boostPercent + '% for ' + formatMinutes(info.boostMinutes);
        return reward;
    }

    function showFullPanel(bountyCode, discordUrl, info) {
        var root = createRoot();
        root.textContent = '';

        var panel = document.createElement('section');
        panel.className = 'gunz-daily-bounty-panel';
        panel.setAttribute('role', 'dialog');
        panel.setAttribute('aria-label', 'Daily bounty reward code');

        var closeBtn = document.createElement('button');
        closeBtn.className = 'gunz-daily-bounty-close';
        closeBtn.type = 'button';
        closeBtn.setAttribute('aria-label', 'Close daily bounty reward');
        closeBtn.textContent = 'x';
        closeBtn.addEventListener('click', removeCurrent);

        var jewelWrap = document.createElement('div');
        jewelWrap.className = 'gunz-daily-bounty-jewel-wrap';

        var jewel = document.createElement('img');
        jewel.className = 'gunz-daily-bounty-jewel';
        jewel.src = JEWEL_ASSET_PATH;
        jewel.alt = '';
        jewel.decoding = 'async';
        jewelWrap.appendChild(jewel);

        var content = document.createElement('div');
        content.className = 'gunz-daily-bounty-content';

        var eyebrow = document.createElement('div');
        eyebrow.className = 'gunz-daily-bounty-eyebrow';
        eyebrow.textContent = 'Daily Bounty';

        var title = document.createElement('div');
        title.className = 'gunz-daily-bounty-title';
        title.textContent = getTitleText(info);

        var reward = createRewardLine(info);

        var codeRow = document.createElement('button');
        codeRow.className = 'gunz-daily-bounty-code';
        codeRow.type = 'button';
        codeRow.setAttribute('aria-label', 'Copy daily bounty code');
        codeRow.textContent = bountyCode;

        var copied = document.createElement('span');
        copied.className = 'gunz-daily-bounty-copied';
        copied.textContent = 'Copied';

        var hint = createClaimHint();

        var actions = document.createElement('div');
        actions.className = 'gunz-daily-bounty-actions';

        var copyBtn = document.createElement('button');
        copyBtn.className = 'gunz-daily-bounty-btn gunz-daily-bounty-btn-secondary';
        copyBtn.type = 'button';
        copyBtn.textContent = 'Copy Code';

        var discordBtn = document.createElement('button');
        discordBtn.className = 'gunz-daily-bounty-btn gunz-daily-bounty-btn-primary';
        discordBtn.type = 'button';
        discordBtn.textContent = 'Open Discord';

        codeRow.addEventListener('click', function () {
            copyToClipboard(bountyCode, copied);
        });
        copyBtn.addEventListener('click', function () {
            copyToClipboard(bountyCode, copied);
        });
        discordBtn.addEventListener('click', function () {
            openDiscord(discordUrl);
        });

        actions.appendChild(copyBtn);
        actions.appendChild(discordBtn);

        content.appendChild(eyebrow);
        content.appendChild(title);
        if (reward) content.appendChild(reward);
        content.appendChild(codeRow);
        content.appendChild(hint);
        content.appendChild(copied);
        content.appendChild(actions);

        panel.appendChild(closeBtn);
        panel.appendChild(jewelWrap);
        panel.appendChild(content);
        root.appendChild(panel);

        window.requestAnimationFrame(function () {
            root.classList.add('is-showing');
        });

        scheduleDismiss(FULL_PANEL_DISMISS_MS);
    }

    function showCompactBadge(bountyCode, discordUrl, info) {
        var root = createRoot();
        root.textContent = '';

        var badge = document.createElement('button');
        badge.className = 'gunz-daily-bounty-compact';
        badge.type = 'button';
        badge.setAttribute('aria-label', 'Open daily bounty reward code');

        var jewel = document.createElement('img');
        jewel.className = 'gunz-daily-bounty-compact-jewel';
        jewel.src = JEWEL_ASSET_PATH;
        jewel.alt = '';
        jewel.decoding = 'async';

        var label = document.createElement('span');
        label.className = 'gunz-daily-bounty-compact-label';
        label.textContent = getCompactLabelText(info);

        badge.appendChild(jewel);
        badge.appendChild(label);
        badge.addEventListener('click', function () {
            showMobileDetailPanel(bountyCode, discordUrl, info);
        });

        root.appendChild(badge);

        window.requestAnimationFrame(function () {
            root.classList.add('is-showing');
        });

        scheduleDismiss(COMPACT_BADGE_DISMISS_MS);
    }

    function showMobileDetailPanel(bountyCode, discordUrl, info) {
        var root = createRoot();
        root.textContent = '';

        var panel = document.createElement('section');
        panel.className = 'gunz-daily-bounty-mobile-panel';
        panel.setAttribute('role', 'dialog');
        panel.setAttribute('aria-label', 'Daily bounty reward code');

        var closeBtn = document.createElement('button');
        closeBtn.className = 'gunz-daily-bounty-close gunz-daily-bounty-mobile-close';
        closeBtn.type = 'button';
        closeBtn.setAttribute('aria-label', 'Close daily bounty reward');
        closeBtn.textContent = 'x';
        closeBtn.addEventListener('click', removeCurrent);

        var header = document.createElement('div');
        header.className = 'gunz-daily-bounty-mobile-header';

        var jewel = document.createElement('img');
        jewel.className = 'gunz-daily-bounty-mobile-jewel';
        jewel.src = JEWEL_ASSET_PATH;
        jewel.alt = '';
        jewel.decoding = 'async';

        var heading = document.createElement('div');
        heading.className = 'gunz-daily-bounty-mobile-heading';

        var eyebrow = document.createElement('div');
        eyebrow.className = 'gunz-daily-bounty-eyebrow';
        eyebrow.textContent = 'Daily Bounty';

        var title = document.createElement('div');
        title.className = 'gunz-daily-bounty-title';
        title.textContent = getTitleText(info);

        var reward = createRewardLine(info);

        var codeRow = document.createElement('button');
        codeRow.className = 'gunz-daily-bounty-code';
        codeRow.type = 'button';
        codeRow.setAttribute('aria-label', 'Copy daily bounty code');
        codeRow.textContent = bountyCode;

        var copied = document.createElement('span');
        copied.className = 'gunz-daily-bounty-copied';
        copied.textContent = 'Copied';

        var hint = createClaimHint();

        var actions = document.createElement('div');
        actions.className = 'gunz-daily-bounty-actions gunz-daily-bounty-mobile-actions';

        var copyBtn = document.createElement('button');
        copyBtn.className = 'gunz-daily-bounty-btn gunz-daily-bounty-btn-secondary';
        copyBtn.type = 'button';
        copyBtn.textContent = 'Copy Code';

        var discordBtn = document.createElement('button');
        discordBtn.className = 'gunz-daily-bounty-btn gunz-daily-bounty-btn-primary';
        discordBtn.type = 'button';
        discordBtn.textContent = 'Open Discord';

        codeRow.addEventListener('click', function () {
            copyToClipboard(bountyCode, copied);
        });
        copyBtn.addEventListener('click', function () {
            copyToClipboard(bountyCode, copied);
        });
        discordBtn.addEventListener('click', function () {
            openDiscord(discordUrl);
        });

        heading.appendChild(eyebrow);
        heading.appendChild(title);
        header.appendChild(jewel);
        header.appendChild(heading);
        actions.appendChild(copyBtn);
        actions.appendChild(discordBtn);

        panel.appendChild(closeBtn);
        panel.appendChild(header);
        if (reward) panel.appendChild(reward);
        panel.appendChild(codeRow);
        panel.appendChild(hint);
        panel.appendChild(copied);
        panel.appendChild(actions);
        root.appendChild(panel);

        root.classList.add('is-showing');
        scheduleDismiss(MOBILE_PANEL_DISMISS_MS);
    }

    // info is optional: { kind, boostPercent, boostMinutes }; kind 1 = XP boost ticket.
    function show(code, discordUrl, expiresInSec, bpAmount, info) {
        var bountyCode = cleanText(code);
        if (!bountyCode) {
            console.warn('[DailyBounty] Missing bounty code.');
            return;
        }

        if (isCompactViewport()) {
            showCompactBadge(bountyCode, discordUrl, info);
            return;
        }

        showFullPanel(bountyCode, discordUrl, info);
    }

    window['gunzDailyBounty'] = {
        show: show,
        hide: removeCurrent,
        assetPath: JEWEL_ASSET_PATH
    };
}());

(function () {
    'use strict';

    var DEFAULT_REGISTER_API_BASE = 'https://gunz-api.sigr.io';
    var REGISTER_GOOGLE_PATH = '/register/google';

    function cleanString(value) {
        if (value === null || typeof value === 'undefined') return '';
        return String(value).trim();
    }

    function trimTrailingSlash(value) {
        return value.replace(/\/+$/, '');
    }

    function readRegisterApiBase() {
        var configuredBase = cleanString(window['GUNZ_REGISTER_API_BASE']);
        if (configuredBase) {
            return trimTrailingSlash(configuredBase);
        }

        try {
            var params = new URLSearchParams(window.location.search || '');
            var queryBase = cleanString(params.get('register_api_base'));
            if (queryBase) {
                return trimTrailingSlash(queryBase);
            }
        } catch (error) {
            console.warn('[GoogleSessionLogin] Failed to parse register_api_base query:', error);
        }

        return DEFAULT_REGISTER_API_BASE;
    }

    function getRegisterGoogleUrl() {
        var apiBase = readRegisterApiBase();
        return apiBase ? (apiBase + REGISTER_GOOGLE_PATH) : REGISTER_GOOGLE_PATH;
    }

    function decodeGoogleUserName(idToken) {
        if (!idToken) return '';

        try {
            var parts = idToken.split('.');
            if (parts.length < 2) return '';

            var payload = parts[1].replace(/-/g, '+').replace(/_/g, '/');
            while ((payload.length % 4) !== 0) {
                payload += '=';
            }

            var claims = JSON.parse(window.atob(payload));
            return cleanString(claims.name || claims.email || '');
        } catch (error) {
            console.warn('[GoogleSessionLogin] Failed to decode Google ID token:', error);
            return '';
        }
    }

    function clearStoredGoogleSession() {
        window.localStorage.removeItem('gunz_GoogleSessionToken');
        window.localStorage.removeItem('gunz_GoogleSessionExpiresAt');
        window.localStorage.removeItem('gunz_GoogleUserName');
        window['_pendingSessionLogin'] = null;
    }

    function persistGoogleSession(result) {
        window.localStorage.setItem('gunz_GoogleSessionToken', result.sessionToken);
        window.localStorage.setItem('gunz_GoogleSessionExpiresAt', String(result.expiresAt));
        if (result.userName) {
            window.localStorage.setItem('gunz_GoogleUserName', result.userName);
        }
    }

    async function parseResponseBody(response) {
        var contentType = response.headers.get('content-type') || '';
        if (contentType.indexOf('application/json') >= 0) {
            return response.json();
        }

        var text = await response.text();
        return {
            success: response.ok,
            message: cleanString(text) || 'Unexpected response from registration API.'
        };
    }

    async function exchangeGoogleCredential(idToken) {
        var requestBody = {};
        requestBody['idToken'] = idToken;

        var response = await window.fetch(getRegisterGoogleUrl(), {
            method: 'POST',
            headers: {
                'Content-Type': 'application/json'
            },
            body: JSON.stringify(requestBody)
        });
        var payload = await parseResponseBody(response);

        if (!response.ok || !payload || payload['success'] !== true) {
            throw new Error(cleanString(payload && payload['message']) || 'Google sign-in failed.');
        }

        var sessionToken = cleanString(payload['sessionToken']);
        var expiresAt = Number(payload['expiresAt']);
        if (!sessionToken || !Number.isFinite(expiresAt) || expiresAt <= 0) {
            throw new Error('Registration API did not return a valid session token.');
        }

        return {
            message: cleanString(payload['message']),
            sessionToken: sessionToken,
            expiresAt: expiresAt,
            userName: decodeGoogleUserName(idToken)
        };
    }

    window['gunzGoogleSessionLogin'] = async function (idToken) {
        var normalizedToken = cleanString(idToken);
        if (!normalizedToken) {
            throw new Error('Google sign-in was cancelled.');
        }

        try {
            var result = await exchangeGoogleCredential(normalizedToken);
            persistGoogleSession(result);
            if (typeof window['showSessionConnectPicker'] === 'function') {
                window['showSessionConnectPicker']();
            }

            return result;
        } catch (error) {
            clearStoredGoogleSession();
            throw error;
        }
    };
}());

