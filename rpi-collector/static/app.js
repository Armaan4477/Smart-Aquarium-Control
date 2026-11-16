// Configuration
const REFRESH_INTERVAL_MS = 60000; // 60 seconds
let tempChart = null;

// DOM Elements
const els = {
    connStatus: document.getElementById('conn-status'),
    connText: document.getElementById('conn-text'),
    valIntTemp: document.getElementById('val-int-temp'),
    valExtTemp: document.getElementById('val-ext-temp'),
    valExtHum: document.getElementById('val-ext-hum'),
    relay1: document.getElementById('relay-toggle-1'),
    relay2: document.getElementById('relay-toggle-2'),
    relay3: document.getElementById('relay-toggle-3'),
    valUptime: document.getElementById('val-uptime'),
    lastUpdated: document.getElementById('last-updated'),
    timeRange: document.getElementById('time-range'),
    refreshBtn: document.getElementById('refresh-btn'),
    logsBody: document.getElementById('logs-body'),
    logSearch: document.getElementById('log-search'),
    errorBanner: document.getElementById('system-error-banner'),
    errorText: document.getElementById('system-error-text'),
    emailToggle: document.getElementById('email-toggle'),
    emailStatusBadge: document.getElementById('email-status-badge'),
    btnModeAll: document.getElementById('btn-mode-all'),
    btnModeAlerts: document.getElementById('btn-mode-alerts'),
    emailOptionsContainer: document.getElementById('email-options-container'),
    emailChkStatus: document.getElementById('email-chk-status'),
    emailChkErrors: document.getElementById('email-chk-errors'),
    emailChkOffline: document.getElementById('email-chk-offline'),
    emailIntervalMinutes: document.getElementById('email-interval-minutes'),
    testEmailBtn: document.getElementById('test-email-btn'),
    testEmailText: document.getElementById('test-email-text'),
    testEmailMsg: document.getElementById('test-email-msg'),
    saveSmtpBtn: document.getElementById('save-smtp-btn'),
    smtpSender: document.getElementById('smtp-sender'),
    smtpPassword: document.getElementById('smtp-password'),
    smtpRecipient: document.getElementById('smtp-recipient'),
    smtpHost: document.getElementById('smtp-host'),
    smtpPort: document.getElementById('smtp-port'),
    togglePasswordBtn: document.getElementById('toggle-password-btn'),
    maintHours: document.getElementById('maint-hours'),
    maintMinutes: document.getElementById('maint-minutes'),
    startMaintBtn: document.getElementById('start-maint-btn'),
    stopMaintBtn: document.getElementById('stop-maint-btn'),
    maintStatusText: document.getElementById('maintenance-status-text'),
    maintUntilTime: document.getElementById('maintenance-until-time')
};

// ── Email notification state ───────────────────────────────────────────────
// Guard flag prevents the programmatic .checked = ... assignment from
// re-firing the 'change' event handler and causing recursive API calls.
let _emailUpdating = false;

// State
let currentLogs = [];

// Initialize
document.addEventListener('DOMContentLoaded', () => {
    initChart();
    fetchData();

    // Event Listeners
    els.refreshBtn.addEventListener('click', forceFetchData);
    els.timeRange.addEventListener('change', fetchChartData);
    els.logSearch.addEventListener('input', renderLogs);

    // Email notification event listeners — all guarded against re-entrancy
    if (els.emailToggle) {
        els.emailToggle.addEventListener('change', onEmailMasterToggleChanged);
    }
    if (els.btnModeAll) {
        els.btnModeAll.addEventListener('click', () => onEmailPresetClicked('all'));
    }
    if (els.btnModeAlerts) {
        els.btnModeAlerts.addEventListener('click', () => onEmailPresetClicked('alerts_only'));
    }
    if (els.emailChkStatus) {
        els.emailChkStatus.addEventListener('change', onEmailCategoryToggleChanged);
    }
    if (els.emailChkErrors) {
        els.emailChkErrors.addEventListener('change', onEmailCategoryToggleChanged);
    }
    if (els.emailChkOffline) {
        els.emailChkOffline.addEventListener('change', onEmailCategoryToggleChanged);
    }
    if (els.emailIntervalMinutes) {
        els.emailIntervalMinutes.addEventListener('change', onEmailIntervalChanged);
    }
    if (els.testEmailBtn) {
        els.testEmailBtn.addEventListener('click', onTestEmailClicked);
    }
    if (els.saveSmtpBtn) {
        els.saveSmtpBtn.addEventListener('click', onSaveSmtpClicked);
    }
    if (els.togglePasswordBtn) {
        els.togglePasswordBtn.addEventListener('click', onTogglePasswordVisibility);
    }

    if (els.startMaintBtn) {
        els.startMaintBtn.addEventListener('click', startMaintenance);
        els.stopMaintBtn.addEventListener('click', stopMaintenance);
    }

    // Fetch email config from backend on load — always use server as source of truth
    fetchEmailConfig();
    updateMaintenanceStatus();

    // Auto-refresh
    setInterval(fetchData, REFRESH_INTERVAL_MS);

    // Initialize external links
    initializeLinks();

    // Initialize collapsible sections
    initCollapsibles();
});

// ── Collapsible Sections ───────────────────────────────────────────────────
function initCollapsibles() {
    document.querySelectorAll('.collapsible-header').forEach(btn => {
        btn.addEventListener('click', (e) => {
            // Ignore click if triggered by interactive controls inside the header
            if (e.target.closest('a, button:not(.collapsible-header), input, .toggle-switch')) return;
            const section = btn.closest('.collapsible-section');
            if (!section) return;
            const isOpen = section.classList.toggle('is-open');
            btn.setAttribute('aria-expanded', isOpen ? 'true' : 'false');
        });
    });
}

// ── Email UI helpers ───────────────────────────────────────────────────────

/**
 * Apply server-authoritative email config data to every UI element.
 * This is the ONLY function that mutates checkbox/toggle/badge state.
 * Uses _emailUpdating guard so programmatic .checked assignments
 * do not re-fire change handlers and cause recursive API calls.
 */
function applyEmailConfig(data) {
    _emailUpdating = true;
    try {
        const mode      = data.email_mode   || 'off';
        const enabled   = !!data.email_enabled && mode !== 'off';

        // ── Status badge ──
        if (els.emailStatusBadge) {
            const BADGES = {
                all:         { text: 'Active: All Emails',          bg: 'rgba(52,211,153,0.15)',  color: 'var(--accent-green)',  border: '1px solid var(--accent-green)' },
                alerts_only: { text: 'Active: Alerts Only',         bg: 'rgba(251,146,60,0.15)',  color: 'var(--accent-orange)', border: '1px solid var(--accent-orange)' },
                off:         { text: 'Disabled: Notifications Off', bg: 'rgba(148,163,184,0.15)', color: 'var(--text-secondary)', border: '1px solid rgba(255,255,255,0.15)' },
                custom:      { text: 'Active: Custom',              bg: 'rgba(56,189,248,0.15)',  color: 'var(--accent-blue)',   border: '1px solid var(--accent-blue)' },
            };
            const b = BADGES[mode] || BADGES[enabled ? 'all' : 'off'];
            els.emailStatusBadge.textContent    = b.text;
            els.emailStatusBadge.style.background = b.bg;
            els.emailStatusBadge.style.color      = b.color;
            els.emailStatusBadge.style.border     = b.border;
        }

        // ── Master toggle ──
        if (els.emailToggle) {
            els.emailToggle.checked = enabled;
        }

        // ── Preset buttons ──
        if (els.btnModeAll)    els.btnModeAll.classList.toggle('active',    enabled && mode === 'all');
        if (els.btnModeAlerts) els.btnModeAlerts.classList.toggle('active', enabled && mode === 'alerts_only');

        // ── Per-category checkboxes ──
        // Always reflect the exact prefs the backend returned.
        if (els.emailChkStatus)  els.emailChkStatus.checked  = !!data.include_status_check;
        if (els.emailChkErrors)  els.emailChkErrors.checked   = !!data.include_errors;
        if (els.emailChkOffline) els.emailChkOffline.checked  = !!data.include_offline;

        // ── Status check interval ──
        if (els.emailIntervalMinutes && data.email_interval_minutes !== undefined) {
            els.emailIntervalMinutes.value = data.email_interval_minutes;
        }

    } finally {
        _emailUpdating = false;
    }
}

/**
 * Fetch the full email config from the backend and apply it to the UI.
 * Always use this after any action so the UI reflects persisted state.
 */
async function fetchEmailConfig() {
    try {
        const res = await fetch('/api/email_config');
        if (!res.ok) throw new Error('Failed to fetch email config');
        const data = await res.json();

        // SMTP fields (never overwrite empty with blank)
        if (els.smtpSender)    els.smtpSender.value    = data.smtp_sender    || '';
        if (els.smtpRecipient) els.smtpRecipient.value = data.smtp_recipient || '';
        if (els.smtpHost)      els.smtpHost.value      = data.smtp_host      || 'smtp.gmail.com';
        if (els.smtpPort)      els.smtpPort.value      = data.smtp_port      || 465;
        if (els.smtpPassword) {
            els.smtpPassword.placeholder = data.has_password
                ? 'Password saved in database (leave blank to keep)'
                : 'Google App Password (16 chars)';
        }

        applyEmailConfig(data);
    } catch (e) {
        console.error('Could not fetch email config:', e);
    }
}

/**
 * POST a payload to /api/email_config and apply the returned state.
 * Always sends include_* alongside email_mode so the backend has
 * unambiguous instructions — no double-write conflicts.
 */
async function _saveEmailConfig(payload) {
    const res = await fetch('/api/email_config', {
        method:  'POST',
        headers: { 'Content-Type': 'application/json' },
        body:    JSON.stringify(payload),
    });
    if (!res.ok) {
        const err = await res.json().catch(() => ({}));
        throw new Error(err.message || `HTTP ${res.status}`);
    }
    return res.json();
}

// ── Email event handlers ───────────────────────────────────────────────────

async function onEmailMasterToggleChanged() {
    // Ignore programmatic changes triggered by applyEmailConfig()
    if (_emailUpdating) return;

    const wantEnabled = !!(els.emailToggle && els.emailToggle.checked);

    if (!wantEnabled) {
        // User explicitly turned email off — disable everything
        try {
            const data = await _saveEmailConfig({
                email_mode:           'off',
                email_enabled:        false,
                include_status_check: false,
                include_errors:       false,
                include_offline:      false,
            });
            applyEmailConfig(data);
        } catch (error) {
            console.error('Error disabling emails:', error);
            showEmailMessage('Failed to disable email notifications: ' + error.message, false);
            await fetchEmailConfig(); // restore UI to actual server state
        }
        return;
    }

    // User turned email ON — read current category checkbox states
    let statusVal  = !!(els.emailChkStatus  && els.emailChkStatus.checked);
    let errorsVal  = !!(els.emailChkErrors  && els.emailChkErrors.checked);
    let offlineVal = !!(els.emailChkOffline && els.emailChkOffline.checked);

    // If every category is off, default to "all" so enabling the master
    // toggle always results in a useful configuration
    if (!statusVal && !errorsVal && !offlineVal) {
        statusVal = errorsVal = offlineVal = true;
    }

    const resolvedMode = _resolveMode(statusVal, errorsVal, offlineVal);

    try {
        const data = await _saveEmailConfig({
            email_mode:           resolvedMode,
            email_enabled:        true,
            include_status_check: statusVal,
            include_errors:       errorsVal,
            include_offline:      offlineVal,
        });
        applyEmailConfig(data);
    } catch (error) {
        console.error('Error enabling emails:', error);
        showEmailMessage('Failed to update email settings: ' + error.message, false);
        await fetchEmailConfig();
    }
}

async function onEmailPresetClicked(targetMode) {
    if (_emailUpdating) return;

    // Determine the canonical pref flags for the chosen preset
    const statusVal  = (targetMode === 'all');
    const errorsVal  = true;   // both presets enable error alerts
    const offlineVal = true;   // both presets enable offline alerts

    try {
        const data = await _saveEmailConfig({
            email_mode:           targetMode,
            email_enabled:        true,
            include_status_check: statusVal,
            include_errors:       errorsVal,
            include_offline:      offlineVal,
        });
        applyEmailConfig(data);
    } catch (error) {
        console.error('Error setting email preset:', error);
        showEmailMessage('Failed to update notification mode: ' + error.message, false);
        await fetchEmailConfig();
    }
}

async function onEmailCategoryToggleChanged() {
    if (_emailUpdating) return;

    const statusVal  = !!(els.emailChkStatus  && els.emailChkStatus.checked);
    const errorsVal  = !!(els.emailChkErrors  && els.emailChkErrors.checked);
    const offlineVal = !!(els.emailChkOffline && els.emailChkOffline.checked);

    // All off → turn email off entirely
    const allOff    = !statusVal && !errorsVal && !offlineVal;
    const resolvedMode = allOff ? 'off' : _resolveMode(statusVal, errorsVal, offlineVal);

    try {
        const data = await _saveEmailConfig({
            email_mode:           resolvedMode,
            email_enabled:        !allOff,
            include_status_check: statusVal,
            include_errors:       errorsVal,
            include_offline:      offlineVal,
        });
        applyEmailConfig(data);
    } catch (error) {
        console.error('Error updating email preferences:', error);
        showEmailMessage('Failed to update preferences: ' + error.message, false);
        await fetchEmailConfig();
    }
}

async function onEmailIntervalChanged() {
    if (_emailUpdating) return;
    let mins = parseInt(els.emailIntervalMinutes ? els.emailIntervalMinutes.value : 90, 10);
    if (isNaN(mins) || mins < 5) mins = 5;
    if (mins > 1440) mins = 1440;
    if (els.emailIntervalMinutes) els.emailIntervalMinutes.value = mins;

    try {
        const data = await _saveEmailConfig({
            email_interval_minutes: mins
        });
        applyEmailConfig(data);
        showEmailMessage(`Routine status check frequency set to every ${mins} minutes.`, true);
    } catch (err) {
        console.error('Error saving email interval:', err);
        showEmailMessage('Failed to update email interval: ' + err.message, false);
        await fetchEmailConfig();
    }
}

/** Derive the named mode from three boolean pref flags. */
function _resolveMode(status, errors, offline) {
    if (status && errors && offline)   return 'all';
    if (!status && errors && offline)  return 'alerts_only';
    return 'custom';
}

async function onSaveSmtpClicked() {
    if (!els.saveSmtpBtn) return;
    const originalText = els.saveSmtpBtn.textContent;
    els.saveSmtpBtn.textContent = "Saving...";
    els.saveSmtpBtn.disabled = true;

    const payload = {
        smtp_sender: (els.smtpSender ? els.smtpSender.value.trim() : ""),
        smtp_recipient: (els.smtpRecipient ? els.smtpRecipient.value.trim() : ""),
        smtp_host: (els.smtpHost ? els.smtpHost.value.trim() : "smtp.gmail.com"),
        smtp_port: (els.smtpPort ? parseInt(els.smtpPort.value) || 465 : 465)
    };

    if (els.emailIntervalMinutes && els.emailIntervalMinutes.value) {
        const mins = parseInt(els.emailIntervalMinutes.value, 10);
        if (!isNaN(mins) && mins >= 5 && mins <= 1440) {
            payload.email_interval_minutes = mins;
        }
    }

    if (els.smtpPassword && els.smtpPassword.value.trim()) {
        payload.smtp_password = els.smtpPassword.value.trim();
    }

    try {
        const res = await fetch('/api/email_config', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify(payload)
        });
        const data = await res.json();
        if (res.ok) {
            applyEmailConfig(data);
            showEmailMessage("Email and SMTP settings saved successfully to database.", true);
            if (els.smtpPassword && payload.smtp_password) {
                els.smtpPassword.value = '';
                els.smtpPassword.placeholder = 'Password saved in database (leave blank to keep)';
            }
        } else {
            showEmailMessage("Failed to save email settings: " + (data.message || "Unknown error"), false);
        }
    } catch (err) {
        showEmailMessage("Network error saving email settings: " + (err.message || err), false);
    } finally {
        els.saveSmtpBtn.textContent = originalText;
        els.saveSmtpBtn.disabled = false;
    }
}

async function onTestEmailClicked() {
    if (!els.testEmailBtn) return;

    // Auto-save current typed credentials if present before testing
    if (els.smtpSender && els.smtpRecipient) {
        const payload = {
            smtp_sender: els.smtpSender.value.trim(),
            smtp_recipient: els.smtpRecipient.value.trim(),
            smtp_host: (els.smtpHost ? els.smtpHost.value.trim() : "smtp.gmail.com"),
            smtp_port: (els.smtpPort ? parseInt(els.smtpPort.value) || 465 : 465)
        };
        if (els.emailIntervalMinutes && els.emailIntervalMinutes.value) {
            const mins = parseInt(els.emailIntervalMinutes.value, 10);
            if (!isNaN(mins) && mins >= 5 && mins <= 1440) {
                payload.email_interval_minutes = mins;
            }
        }
        if (els.smtpPassword && els.smtpPassword.value.trim()) {
            payload.smtp_password = els.smtpPassword.value.trim();
        }
        if (payload.smtp_sender || payload.smtp_recipient) {
            await fetch('/api/email_config', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify(payload)
            }).catch(() => {});
        }
    }

    els.testEmailBtn.disabled = true;
    if (els.testEmailText) els.testEmailText.textContent = "Sending Test Email...";
    showEmailMessage("Attempting to connect to SMTP server and send test message...", null);

    try {
        const res = await fetch('/api/email_test', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' }
        });
        const data = await res.json().catch(() => ({ message: "Server returned non-JSON response." }));

        if (res.ok && data.success !== false) {
            showEmailMessage(data.message || "Test email dispatched successfully! Check your inbox.", true);
        } else {
            showEmailMessage(data.message || "Failed to dispatch test email.", false);
        }
    } catch (err) {
        showEmailMessage("Network connection error: " + (err.message || err), false);
    } finally {
        els.testEmailBtn.disabled = false;
        if (els.testEmailText) els.testEmailText.textContent = "Send Test Email";
    }
}

function showEmailMessage(msg, isSuccess) {
    if (!els.testEmailMsg) return;
    els.testEmailMsg.style.display = "block";
    if (isSuccess === true) {
        els.testEmailMsg.style.color = "var(--accent-green)";
        els.testEmailMsg.style.borderColor = "var(--accent-green)";
    } else if (isSuccess === false) {
        els.testEmailMsg.style.color = "var(--accent-red)";
        els.testEmailMsg.style.borderColor = "rgba(239, 68, 68, 0.4)";
    } else {
        els.testEmailMsg.style.color = "var(--accent-blue)";
        els.testEmailMsg.style.borderColor = "rgba(56, 189, 248, 0.4)";
    }
    els.testEmailMsg.textContent = msg;
}

function onTogglePasswordVisibility() {
    if (!els.smtpPassword || !els.togglePasswordBtn) return;
    if (els.smtpPassword.type === "password") {
        els.smtpPassword.type = "text";
        els.togglePasswordBtn.textContent = "Hide";
    } else {
        els.smtpPassword.type = "password";
        els.togglePasswordBtn.textContent = "Show";
    }
}

async function startMaintenance() {
    const hours = parseInt(els.maintHours.value) || 0;
    const mins = parseInt(els.maintMinutes.value) || 0;
    if (hours === 0 && mins === 0) {
        alert("Please enter a duration greater than 0");
        return;
    }
    
    els.startMaintBtn.disabled = true;
    try {
        const res = await fetch('/api/maintenance', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ action: 'start', hours: hours, minutes: mins })
        });
        if (!res.ok) {
            const data = await res.json();
            throw new Error(data.error || 'Failed to start maintenance');
        }
        await updateMaintenanceStatus();
        els.maintHours.value = '';
        els.maintMinutes.value = '';
    } catch (e) {
        console.error(e);
        alert(e.message);
    } finally {
        els.startMaintBtn.disabled = false;
    }
}

async function stopMaintenance() {
    els.stopMaintBtn.disabled = true;
    try {
        const res = await fetch('/api/maintenance', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ action: 'stop' })
        });
        if (!res.ok) throw new Error('Failed to stop maintenance');
        await updateMaintenanceStatus();
    } catch (e) {
        console.error(e);
        alert(e.message);
    } finally {
        els.stopMaintBtn.disabled = false;
    }
}

async function updateMaintenanceStatus() {
    try {
        const res = await fetch('/api/maintenance');
        if (!res.ok) return;
        const data = await res.json();
        
        const maintHeaderBadge = document.getElementById('maint-header-badge');
        if (data.active && data.until) {
            els.startMaintBtn.style.display = 'none';
            els.stopMaintBtn.style.display = 'block';
            els.maintStatusText.style.display = 'block';
            if (maintHeaderBadge) maintHeaderBadge.style.display = 'inline-block';
            
            // Format time
            const untilDate = new Date(data.until);
            els.maintUntilTime.textContent = untilDate.toLocaleTimeString([], {hour: '2-digit', minute:'2-digit'});
        } else {
            els.startMaintBtn.style.display = 'block';
            els.stopMaintBtn.style.display = 'none';
            els.maintStatusText.style.display = 'none';
            if (maintHeaderBadge) maintHeaderBadge.style.display = 'none';
        }
    } catch (e) {
        console.error("Could not fetch maintenance status:", e);
    }
}
async function initializeLinks() {
    try {
        const res = await fetch('/api/config');
        if (!res.ok) throw new Error('Failed to fetch config');
        const config = await res.json();
        
        window.ESP32_IP = config.esp32_ip;
        // Route control panel links through the server-side proxy instead of
        // directly to the ESP32 IP. This prevents Chrome's Private Network
        // Access (PNA) blocks that occur when the WebUI is accessed over HTTPS
        // and the browser would otherwise open a direct link to 192.168.x.x.
        document.getElementById('link-main-sched').href = '/proxy/mainSchedules';
        document.getElementById('link-temp-sched').href = '/proxy/tempschedules';
        document.getElementById('link-device-settings').href = '/proxy/devicesettings';
    } catch (e) {
        console.error("Could not initialize links:", e);
    }
}

// Set Connection Status
function setConnectionStatus(status) {
    els.connStatus.className = 'dot ' + status;
    switch(status) {
        case 'loading': els.connText.textContent = 'Updating...'; break;
        case 'online': els.connText.textContent = 'Live'; break;
        case 'error': els.connText.textContent = 'Offline'; break;
    }
}

// Format Uptime
function formatUptime(seconds, days) {
    if (days > 0) return `${days}d ${Math.floor((seconds % 86400) / 3600)}h`;
    const h = Math.floor(seconds / 3600);
    const m = Math.floor((seconds % 3600) / 60);
    if (h > 0) return `${h}h ${m}m`;
    return `${m}m`;
}

// Format Date
function formatDateTime(isoString) {
    if (!isoString) return '--';
    
    let d;
    // Check if it matches DD/MM/YYYY HH:MM:SS format from ESP32
    const match = isoString.match(/^(\d{2})\/(\d{2})\/(\d{4}) (\d{2}):(\d{2}):(\d{2})$/);
    if (match) {
        // match: 1=DD, 2=MM, 3=YYYY, 4=HH, 5=mm, 6=ss
        d = new Date(match[3], match[2] - 1, match[1], match[4], match[5], match[6]);
    } else {
        d = new Date(isoString);
    }
    
    if (isNaN(d.getTime())) return isoString;
    return d.toLocaleString(undefined, { 
        month: 'short', day: 'numeric', 
        hour: '2-digit', minute: '2-digit', second: '2-digit'
    });
}

// Force Fetch Data (Ping ESP32)
async function forceFetchData() {
    const originalText = els.refreshBtn.textContent;
    els.refreshBtn.textContent = '...';
    els.refreshBtn.disabled = true;
    setConnectionStatus('loading');
    try {
        const res = await fetch('/api/force_refresh', { method: 'POST' });
        if (!res.ok) throw new Error('Force refresh request failed');
        await fetchData();
    } catch (e) {
        console.error("Force refresh failed:", e);
        alert("Failed to force refresh. Check connection.");
        setConnectionStatus('error');
    } finally {
        els.refreshBtn.textContent = originalText;
        els.refreshBtn.disabled = false;
    }
}

// Fetch All Data
async function fetchData() {
    setConnectionStatus('loading');
    try {
        const [isOffline] = await Promise.all([
            fetchLatestStatus(),
            fetchChartData(),
            fetchLogs()
        ]);
        
        if (isOffline) {
            setConnectionStatus('error');
        } else {
            setConnectionStatus('online');
        }
        
        els.lastUpdated.textContent = new Date().toLocaleTimeString();
    } catch (error) {
        console.error("Fetch error:", error);
        setConnectionStatus('error');
    }
}

// Fetch Latest Status
async function fetchLatestStatus() {
    const res = await fetch('/temperature/latest');
    if (!res.ok) throw new Error('Status fetch failed');
    const data = await res.json();
    
    // Temps
    els.valIntTemp.innerHTML = data.internal_c !== null ? `${data.internal_c.toFixed(1)}°C` : '--°C';
    els.valExtTemp.innerHTML = data.external_c !== null ? `${data.external_c.toFixed(1)}°C` : '--°C';

    // Humidity
    if (els.valExtHum) {
        if (data.external_hum !== null && data.external_hum !== undefined) {
            els.valExtHum.textContent = `${data.external_hum.toFixed(1)}%`;
            els.valExtHum.style.color = '';
        } else {
            els.valExtHum.textContent = '--%';
            els.valExtHum.style.color = '';
        }
    }

    if (data.is_offline) {
        // Append "(last known)" hint inline for temp values
        const offlineHint = ' <span style="font-size:0.7rem;font-weight:600;color:var(--accent-orange);vertical-align:middle;">(last known)</span>';
        if (data.internal_c !== null) {
            els.valIntTemp.innerHTML += offlineHint;
        }
        if (data.external_c !== null) {
            els.valExtTemp.innerHTML += offlineHint;
        }
        // Tint humidity value orange when offline
        if (els.valExtHum && data.external_hum !== null && data.external_hum !== undefined) {
            els.valExtHum.style.color = 'var(--accent-orange)';
        }
    }

    
    // Uptime
    // Show '--' when offline OR when the container just restarted and hasn't
    // yet received its first health ping (uptime_pending = true).
    if (data.is_offline || data.uptime_pending) {
        els.valUptime.textContent = "--";
    } else {
        els.valUptime.textContent = formatUptime(data.uptime_seconds, data.uptime_days);
    }
    
    // Error Banner
    if (data.docker_disabled) {
        let link = '/proxy/dockerConfig';
        els.errorText.innerHTML = `<strong>Docker Integration Disabled:</strong> The collector cannot fetch the latest status. Please enable it in the <a href="${link}" style="color: inherit; text-decoration: underline;" target="_blank" rel="noopener noreferrer">Docker Settings</a> on the ESP32.`;
        els.errorBanner.classList.remove('hidden');
        els.errorBanner.style.backgroundColor = '#ffc107';
        els.errorBanner.style.borderColor = 'transparent';
        els.errorBanner.style.boxShadow = 'none';
        els.errorBanner.style.color = '#333';
        els.errorText.style.color = '#333';
    } else if ((data.active_errors && data.active_errors > 0) || (data.acknowledged_errors && data.acknowledged_errors > 0)) {
        let errs = [];
        let ackErrs = [];
        if (data.active_errors > 0) {
            if (data.active_errors & 1) errs.push("WiFi Disconnected");
            if (data.active_errors & 2) errs.push("Time Sync Failed");
            if (data.active_errors & 4) errs.push("Water Temp Sensor Failed");
            if (data.active_errors & 8) errs.push("Ambient Temp Sensor Failed");
            if (data.active_errors & 16) errs.push("External RTC Error");
        }
        if (data.acknowledged_errors > 0) {
            if (data.acknowledged_errors & 1) ackErrs.push("WiFi Disconnected");
            if (data.acknowledged_errors & 2) ackErrs.push("Time Sync Failed");
            if (data.acknowledged_errors & 4) ackErrs.push("Water Temp Sensor Failed");
            if (data.acknowledged_errors & 8) ackErrs.push("Ambient Temp Sensor Failed");
            if (data.acknowledged_errors & 16) ackErrs.push("External RTC Error");
        }
        
        let msgParts = [];
        if (errs.length > 0) {
            msgParts.push("System Errors: " + errs.join(" | "));
        }
        if (ackErrs.length > 0) {
            msgParts.push("Acknowledged: " + ackErrs.join(" | "));
        }
        
        els.errorText.innerHTML = msgParts.join("<br>");
        els.errorBanner.classList.remove('hidden');
        
        if (data.active_errors === 0 && data.acknowledged_errors > 0) {
            els.errorBanner.style.backgroundColor = 'rgba(255, 152, 0, 0.1)';
            els.errorBanner.style.borderColor = 'rgba(255, 152, 0, 0.2)';
            els.errorBanner.style.boxShadow = '0 0 20px rgba(255, 152, 0, 0.2)';
            els.errorBanner.style.color = '#ffb74d';
            els.errorText.style.color = '#ffb74d';
        } else {
            // Reset styles to default error styling
            els.errorBanner.style.backgroundColor = '';
            els.errorBanner.style.borderColor = '';
            els.errorBanner.style.boxShadow = '';
            els.errorBanner.style.color = '';
            els.errorText.style.color = '';
        }
    } else {
        els.errorBanner.classList.add('hidden');
    }
    
    // Relays
    updateRelayBadge(els.relay1, document.getElementById('override-1'), data.relay1, data.override1);
    updateRelayBadge(els.relay2, document.getElementById('override-2'), data.relay2, data.override2);
    // Assuming relay 3 uses override 1 logic per backend implementation
    updateRelayBadge(els.relay3, document.getElementById('override-3'), data.relay3, data.override1); 
    
    return data.is_offline;
}

function updateRelayBadge(relayEl, overrideEl, state, override) {
    if (state === 1) {
        relayEl.classList.add('on');
        relayEl.textContent = 'ON';
    } else {
        relayEl.classList.remove('on');
        relayEl.textContent = 'OFF';
    }
    
    if (override === 1) {
        overrideEl.classList.remove('hidden');
    } else {
        overrideEl.classList.add('hidden');
    }
}

// Control Relays
async function toggleRelay(relayNumber) {
    const el = document.getElementById(`relay-toggle-${relayNumber}`);
    const originalText = el.textContent;
    el.textContent = '...';
    try {
        const res = await fetch(`/proxy/relay/${relayNumber}`, { method: 'POST' });
        if (!res.ok) throw new Error('Failed to toggle relay');
        // Immediately fetch status to update UI
        await fetchLatestStatus();
    } catch (e) {
        console.error(e);
        el.textContent = originalText;
        alert("Error toggling relay. Check connection.");
    }
}

// Toggle Feeding Mode
async function toggleFeedingMode() {
    const el = document.getElementById('btn-feeding');
    const originalText = el.textContent;
    el.textContent = '...';
    try {
        const res = await fetch('/proxy/api/feeding_mode', { method: 'POST' });
        if (!res.ok) throw new Error('Failed to toggle feeding mode');
        await fetchLatestStatus();
    } catch (e) {
        console.error(e);
        alert("Error toggling feeding mode. Check connection.");
    } finally {
        el.textContent = originalText;
    }
}

// Change Light
async function changeLight() {
    const el = document.getElementById('btn-light-mode');
    const originalText = el.textContent;
    el.textContent = '...';
    try {
        const res = await fetch('/proxy/relay/oneclick', { method: 'POST' });
        if (!res.ok) {
            let errMsg = 'Check connection.';
            try {
                const data = await res.json();
                if (data.error) errMsg = data.error;
            } catch(e) {}
            throw new Error(errMsg);
        }
        await fetchLatestStatus();
    } catch (e) {
        console.error(e);
        alert("Error changing light: " + e.message);
    } finally {
        el.textContent = originalText;
    }
}

// Initialize Chart.js
function initChart() {
    const ctx = document.getElementById('tempChart').getContext('2d');
    
    Chart.defaults.color = '#94a3b8';
    Chart.defaults.font.family = "'Outfit', sans-serif";
    
    tempChart = new Chart(ctx, {
        type: 'line',
        data: {
            datasets: [
                {
                    label: 'Water Temp °C',
                    borderColor: '#38bdf8', // accent-blue
                    backgroundColor: 'rgba(56, 189, 248, 0.1)',
                    borderWidth: 2,
                    pointRadius: 0,
                    pointHoverRadius: 6,
                    fill: true,
                    tension: 0.4,
                    yAxisID: 'y',
                    data: []
                },
                {
                    label: 'Ambient Temp °C',
                    borderColor: '#34d399', // accent-green
                    backgroundColor: 'rgba(52, 211, 153, 0.05)',
                    borderWidth: 2,
                    borderDash: [5, 5],
                    pointRadius: 0,
                    pointHoverRadius: 6,
                    fill: false,
                    tension: 0.4,
                    yAxisID: 'y',
                    data: []
                },
                {
                    label: 'Humidity %',
                    borderColor: '#fb923c', // accent-orange
                    backgroundColor: 'rgba(251, 146, 60, 0.05)',
                    borderWidth: 2,
                    borderDash: [3, 4],
                    pointRadius: 0,
                    pointHoverRadius: 6,
                    fill: false,
                    tension: 0.4,
                    yAxisID: 'yHum',
                    data: []
                }
            ]
        },
        options: {
            responsive: true,
            maintainAspectRatio: false,
            interaction: {
                mode: 'index',
                intersect: false,
            },
            plugins: {
                tooltip: {
                    backgroundColor: 'rgba(15, 23, 42, 0.9)',
                    titleColor: '#f8fafc',
                    bodyColor: '#f8fafc',
                    borderColor: 'rgba(255, 255, 255, 0.1)',
                    borderWidth: 1,
                    padding: 12,
                    boxPadding: 6,
                    usePointStyle: true,
                    callbacks: {
                        label: function(context) {
                            let label = context.dataset.label || '';
                            if (label) label += ': ';
                            if (context.parsed.y !== null) {
                                if (context.dataset.yAxisID === 'yHum') {
                                    label += context.parsed.y.toFixed(1) + '%';
                                } else {
                                    label += context.parsed.y.toFixed(2) + '°C';
                                }
                            }
                            return label;
                        }
                    }
                },
                legend: {
                    position: 'top',
                    labels: { usePointStyle: true, boxWidth: 8 }
                }
            },
            scales: {
                x: {
                    type: 'time',
                    time: {
                        unit: 'hour',
                        stepSize: 2,
                        tooltipFormat: 'MMM D, HH:mm',
                        displayFormats: {
                            minute: 'HH:mm',
                            hour:   'HH:mm',
                            day:    'MMM D'
                        }
                    },
                    grid: { color: 'rgba(255, 255, 255, 0.05)' },
                    border: { display: false },
                    ticks: {
                        maxRotation: 0,
                        autoSkip: true,
                        autoSkipPadding: 20
                    }
                },
                y: {
                    grid: { color: 'rgba(255, 255, 255, 0.05)' },
                    border: { display: false },
                    ticks: {
                        callback: function(value) {
                            // Use 2 dp when the visible Y range is narrow (< 1 °C)
                            // so closely-packed values remain distinguishable.
                            const range = this.max - this.min;
                            const decimals = range < 1 ? 2 : 1;
                            return value.toFixed(decimals) + '°C';
                        }
                    }
                },
                yHum: {
                    position: 'right',
                    min: 0,
                    max: 100,
                    grid: { display: false },
                    border: { display: false },
                    ticks: {
                        color: '#fb923c',
                        callback: function(value) { return value.toFixed(0) + '%'; }
                    }
                }
            }
        }
    });
}

// ── Chart helpers ──────────────────────────────────────────────────────────

/**
 * Downsample an array to at most maxPoints entries by picking every Nth point.
 * Always keeps the first and last point so the visible range stays intact.
 */
function _downsample(arr, maxPoints) {
    if (arr.length <= maxPoints) return arr;
    const step = Math.ceil(arr.length / maxPoints);
    const result = [];
    for (let i = 0; i < arr.length; i += step) result.push(arr[i]);
    // Ensure the last real point is always included
    if (result[result.length - 1] !== arr[arr.length - 1]) {
        result.push(arr[arr.length - 1]);
    }
    return result;
}

/**
 * Return midnight boundaries (local time) between start and end as Date objects.
 */
function _midnightsBetween(start, end) {
    const midnights = [];
    // Start from the midnight after 'start'
    const d = new Date(start);
    d.setHours(24, 0, 0, 0); // next local midnight
    while (d <= end) {
        midnights.push(new Date(d));
        d.setDate(d.getDate() + 1);
    }
    return midnights;
}

// Persist day-boundary info so the afterDraw plugin can read it
let _dayBoundaries = []; // array of Date objects at local midnight
let _showDayLines = false;

// Register a Chart.js plugin that draws vertical dotted day-separator lines
// and date labels rendered INSIDE the chart area (near the top of each line)
// to avoid colliding with Chart.js's own tick labels on the x-axis.
Chart.register({
    id: 'dayBoundaryLines',
    afterDraw(chart) {
        if (!_showDayLines || _dayBoundaries.length === 0) return;
        const { ctx, scales: { x, y } } = chart;
        const top    = y.top;
        const bottom = y.bottom;

        const LABEL_FONT   = '11px Outfit, sans-serif';
        const LABEL_PAD_X  = 6;   // horizontal padding inside the pill
        const LABEL_PAD_Y  = 3;   // vertical padding inside the pill
        const LABEL_TOP    = top + 8; // distance from the top of the plot area

        ctx.save();

        for (const midnight of _dayBoundaries) {
            const xPx = x.getPixelForValue(midnight.getTime());
            if (xPx < x.left || xPx > x.right) continue;

            // ── Vertical dotted line spanning the full plot area ──
            ctx.setLineDash([4, 6]);
            ctx.strokeStyle = 'rgba(148, 163, 184, 0.28)';
            ctx.lineWidth   = 1;
            ctx.beginPath();
            ctx.moveTo(xPx, top);
            ctx.lineTo(xPx, bottom);
            ctx.stroke();

            // ── Date label pill drawn inside the chart near the top ──
            ctx.setLineDash([]); // solid for the pill
            ctx.font = LABEL_FONT;
            const label     = midnight.toLocaleDateString(undefined, { month: 'short', day: 'numeric' });
            const textW     = ctx.measureText(label).width;
            const pillW     = textW + LABEL_PAD_X * 2;
            const pillH     = 14 + LABEL_PAD_Y * 2;
            const pillX     = xPx - pillW / 2;
            const pillY     = LABEL_TOP;
            const radius    = 4;

            // Pill background
            ctx.beginPath();
            ctx.moveTo(pillX + radius, pillY);
            ctx.lineTo(pillX + pillW - radius, pillY);
            ctx.arcTo(pillX + pillW, pillY, pillX + pillW, pillY + radius, radius);
            ctx.lineTo(pillX + pillW, pillY + pillH - radius);
            ctx.arcTo(pillX + pillW, pillY + pillH, pillX + pillW - radius, pillY + pillH, radius);
            ctx.lineTo(pillX + radius, pillY + pillH);
            ctx.arcTo(pillX, pillY + pillH, pillX, pillY + pillH - radius, radius);
            ctx.lineTo(pillX, pillY + radius);
            ctx.arcTo(pillX, pillY, pillX + radius, pillY, radius);
            ctx.closePath();
            ctx.fillStyle   = 'rgba(14, 30, 58, 0.82)';
            ctx.fill();
            ctx.strokeStyle = 'rgba(148, 163, 184, 0.30)';
            ctx.lineWidth   = 1;
            ctx.stroke();

            // Pill text
            ctx.fillStyle   = 'rgba(186, 208, 232, 0.90)';
            ctx.textAlign   = 'center';
            ctx.textBaseline = 'middle';
            ctx.fillText(label, xPx, pillY + pillH / 2);
        }

        ctx.restore();
    }
});

// Fetch Chart Data
async function fetchChartData() {
    const minutes = parseInt(els.timeRange.value); // raw value is already minutes
    const hours   = minutes / 60;

    // Determine how many raw rows to fetch
    // A reading every minute = 1440 points/day
    let limit = 2000; // 1h, 12h, 24h
    if (hours > 24)   limit = 5000;   // 3 days (4320)
    if (hours >= 120) limit = 12000;  // 5 days (7200) & 7 days (10080)
    if (hours >= 360) limit = 25000;  // 15 days (21600)
    if (hours >= 720) limit = 50000;  // 30 days (43200)
    if (minutes === 0) limit = 100000; // All time

    // ── Accurate 'since' calculation ──
    // Use Date.now() minus the exact millisecond offset to avoid the
    // setHours() roll-over bug that caused ~6h of missing data on 24h view.
    let sinceIso = "";
    let sinceDate = null;
    if (minutes > 0) {
        sinceDate = new Date(Date.now() - minutes * 60 * 1000);
        sinceIso  = sinceDate.toISOString();
    }

    const res = await fetch(`/temperature?limit=${limit}${sinceIso ? `&since=${sinceIso}` : ''}`);
    if (!res.ok) throw new Error('Chart data fetch failed');
    const data = await res.json();

    // API returns DESC order — Chart.js time axis needs ASC
    data.reverse();

    // ── Build raw point arrays ──
    const rawInternal = [];
    const rawExternal = [];
    data.forEach(row => {
        const t = new Date(row.collected_at);
        rawInternal.push({ x: t, y: row.internal_c });
        rawExternal.push({ x: t, y: row.external_c });
    });

    // ── Downsample for multi-day views ──
    // Keep max 300 visible points so the chart is readable without clutter.
    // For 1h / 12h views keep all points (they're few enough already).
    const MAX_POINTS = hours <= 12 ? rawInternal.length : 300;
    const internalData = _downsample(rawInternal, MAX_POINTS);
    const externalData = _downsample(rawExternal, MAX_POINTS);

    // ── Day-boundary lines (only when span > 1 day) ──
    _showDayLines = hours > 24;
    if (_showDayLines && rawInternal.length > 0) {
        const chartStart = sinceDate || rawInternal[0].x;
        const chartEnd   = rawInternal[rawInternal.length - 1].x;
        _dayBoundaries   = _midnightsBetween(chartStart, chartEnd);
    } else {
        _dayBoundaries = [];
    }

    // ── Configure x-axis tick density based on range ──
    // For multi-day views skip hourly ticks and show fewer, cleaner labels.
    let xUnit, xStepSize;
    if (hours <= 2) {
        xUnit = 'minute'; xStepSize = 15;
    } else if (hours <= 12) {
        xUnit = 'hour'; xStepSize = 1;
    } else if (hours <= 24) {
        xUnit = 'hour'; xStepSize = 2;
    } else if (hours <= 72) {
        xUnit = 'hour'; xStepSize = 6;
    } else if (hours <= 168) {
        xUnit = 'hour'; xStepSize = 12;
    } else {
        xUnit = 'day'; xStepSize = 1;
    }

    tempChart.options.scales.x.time.unit     = xUnit;
    tempChart.options.scales.x.time.stepSize = xStepSize;

    // ── Build humidity point array ──
    const rawHumidity = [];
    data.forEach(row => {
        const t = new Date(row.collected_at);
        rawHumidity.push({ x: t, y: row.external_hum });
    });
    const humidityData = _downsample(rawHumidity, MAX_POINTS);

    tempChart.data.datasets[0].data = internalData;
    tempChart.data.datasets[1].data = externalData;
    tempChart.data.datasets[2].data = humidityData;
    tempChart.update();
}

// Fetch Logs
async function fetchLogs() {
    const res = await fetch('/logs?limit=50');
    if (!res.ok) throw new Error('Logs fetch failed');
    currentLogs = await res.json();
    renderLogs();
}

function renderLogs() {
    const searchTerm = els.logSearch.value.toLowerCase();
    
    // Filter
    const filteredLogs = currentLogs.filter(log => 
        log.message.toLowerCase().includes(searchTerm)
    );
    
    // Render
    els.logsBody.innerHTML = '';
    
    if (filteredLogs.length === 0) {
        els.logsBody.innerHTML = '<tr><td colspan="2" style="text-align: center; color: var(--text-secondary);">No logs found.</td></tr>';
        return;
    }
    
    filteredLogs.forEach(log => {
        const tr = document.createElement('tr');
        
        const tdTime = document.createElement('td');
        tdTime.className = 'log-time';
        tdTime.textContent = formatDateTime(log.esp32_time || log.collected_at);
        
        const tdMsg = document.createElement('td');
        tdMsg.className = 'log-msg';
        tdMsg.textContent = log.message;
        
        // Highlight errors
        if (log.message.toLowerCase().includes('error') || log.message.toLowerCase().includes('fail')) {
            tdMsg.classList.add('error-text');
        }
        
        tr.appendChild(tdTime);
        tr.appendChild(tdMsg);
        els.logsBody.appendChild(tr);
    });
}
