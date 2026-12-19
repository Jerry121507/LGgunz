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
