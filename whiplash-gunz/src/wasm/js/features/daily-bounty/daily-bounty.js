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
