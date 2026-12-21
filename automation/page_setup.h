#ifndef PAGE_SETUP_H
#define PAGE_SETUP_H

#include <Arduino.h>

const char setupPage[] PROGMEM = R"html(
<!DOCTYPE html>
<html>
<head>
    <script src="/theme.js"></script>
    <link rel="icon" type="image/png" href="/favicon.png">
    <link rel="shortcut icon" type="image/png" href="/favicon.png">
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Aquarium Control - Setup</title>
    <style>
        :root {
            --primary-color: #1976D2;
            --primary-dark: #0D47A1;
            --primary-light: #BBDEFB;
            --accent-color: #03A9F4;
            --success-color: #4CAF50;
            --warning-color: #FFC107;
            --error-color: #F44336;
            --text-color: #333;
            --text-light: #757575;
            --background-color: #f5f7fa;
            --card-color: #ffffff;
            --border-color: #e0e0e0;
            --border-radius: 8px;
            --shadow: 0 2px 10px rgba(0,0,0,0.1);
            --transition: all 0.25s ease;
        }
        [data-theme="dark"] {
            --primary-color: #2196F3;
            --primary-dark: #1976D2;
            --primary-light: #0D47A1;
            --accent-color: #03A9F4;
            --success-color: #4CAF50;
            --warning-color: #FFD54F;
            --error-color: #F44336;
            --text-color: #E0E0E0;
            --text-light: #9E9E9E;
            --background-color: #121212;
            --card-color: #1E1E1E;
            --border-color: #333333;
            --shadow: 0 2px 10px rgba(0,0,0,0.5);
        }
        * { box-sizing: border-box; margin: 0; padding: 0; font-family: 'Segoe UI', Roboto, Arial, sans-serif; }
        body { background: var(--background-color); color: var(--text-color); line-height: 1.5; min-height: 100vh; }
        header {
            background: linear-gradient(135deg, var(--primary-color), var(--primary-dark));
            color: #fff; padding: 20px; text-align: center; box-shadow: var(--shadow);
        }
        header h1 { font-size: 1.6rem; font-weight: 500; margin-bottom: 4px; }
        header p { opacity: 0.9; font-size: 0.92rem; }
        .container { max-width: 720px; margin: 0 auto; padding: 20px; }
        .card {
            background: var(--card-color); border-radius: var(--border-radius);
            box-shadow: var(--shadow); padding: 22px; margin-bottom: 18px;
        }
        .card h2, .card h3 { color: var(--primary-color); margin-bottom: 10px; font-weight: 500; }
        .muted { color: var(--text-light); font-size: 0.9rem; margin-bottom: 14px; }
        .menu-grid { display: grid; grid-template-columns: 1fr 1fr; gap: 14px; margin-top: 10px; }
        @media (max-width: 560px) { .menu-grid { grid-template-columns: 1fr; } }
        .menu-btn {
            display: flex; flex-direction: column; align-items: flex-start; gap: 4px;
            padding: 16px; border-radius: var(--border-radius); border: 1px solid var(--border-color);
            background: var(--card-color); color: var(--text-color); cursor: pointer;
            text-decoration: none; text-align: left; transition: var(--transition);
        }
        .menu-btn:hover { border-color: var(--primary-color); transform: translateY(-2px); box-shadow: var(--shadow); }
        .menu-btn.primary {
            background: linear-gradient(135deg, var(--primary-color), var(--primary-dark));
            color: #fff; border-color: transparent;
        }
        .menu-btn.primary small { color: rgba(255,255,255,0.85); }
        .menu-btn strong { font-size: 1.05rem; }
        .menu-btn small { font-size: 0.85rem; color: var(--text-light); }

        .stepper { display: flex; justify-content: space-between; margin-bottom: 18px; gap: 6px; }
        .step-pill {
            flex: 1; text-align: center; padding: 8px 4px; border-radius: 6px;
            font-size: 0.78rem; font-weight: 600; background: var(--card-color);
            border: 1px solid var(--border-color); color: var(--text-light);
        }
        .step-pill.active { background: var(--primary-color); color: #fff; border-color: var(--primary-color); }
        .step-pill.done { border-color: var(--success-color); color: var(--success-color); }

        .form-group { margin-bottom: 14px; }
        label { display: block; font-weight: 500; margin-bottom: 5px; font-size: 0.92rem; }
        input[type="text"], input[type="password"], input[type="number"], input[type="time"], select {
            width: 100%; padding: 10px 12px; border: 1px solid var(--border-color);
            border-radius: 6px; background: var(--background-color); color: var(--text-color);
            font-size: 0.95rem;
        }
        .row-2 { display: grid; grid-template-columns: 1fr 1fr; gap: 12px; }
        @media (max-width: 520px) { .row-2 { grid-template-columns: 1fr; } }
        .checkbox-row { display: flex; align-items: center; gap: 8px; margin-bottom: 10px; }
        .checkbox-row input { width: 18px; height: 18px; }
        .days-grid { display: flex; flex-wrap: wrap; gap: 8px; margin-top: 4px; }
        .day-chip {
            display: inline-flex; align-items: center; gap: 4px; padding: 5px 9px;
            border: 1px solid var(--border-color); border-radius: 16px; font-size: 0.82rem; cursor: pointer;
        }
        .btn {
            display: inline-flex; align-items: center; justify-content: center; gap: 6px;
            padding: 10px 18px; border: none; border-radius: 6px; cursor: pointer;
            font-size: 0.95rem; font-weight: 500; transition: var(--transition);
        }
        .btn-primary { background: var(--primary-color); color: #fff; }
        .btn-primary:hover { background: var(--primary-dark); }
        .btn-secondary { background: transparent; border: 1px solid var(--border-color); color: var(--text-color); }
        .btn-secondary:hover { border-color: var(--primary-color); }
        .btn-success { background: var(--success-color); color: #fff; }
        .btn-sm { padding: 7px 12px; font-size: 0.85rem; }
        .wizard-actions {
            display: flex; justify-content: space-between; align-items: center;
            margin-top: 20px; padding-top: 14px; border-top: 1px solid var(--border-color); gap: 10px;
        }
        .list-item {
            display: flex; justify-content: space-between; align-items: center;
            padding: 8px 10px; border: 1px solid var(--border-color); border-radius: 6px;
            margin-bottom: 6px; font-size: 0.88rem;
        }
        .wifi-item {
            display: flex; justify-content: space-between; padding: 8px 10px;
            border: 1px solid var(--border-color); border-radius: 6px; margin-bottom: 6px;
            cursor: pointer; font-size: 0.9rem;
        }
        .wifi-item:hover { border-color: var(--primary-color); }
        .hidden { display: none !important; }

        .modal-backdrop {
            position: fixed; inset: 0; background: rgba(0,0,0,0.6);
            display: flex; align-items: center; justify-content: center; padding: 20px; z-index: 1000;
        }
        .modal-box {
            background: var(--card-color); border-radius: var(--border-radius);
            box-shadow: var(--shadow); max-width: 440px; width: 100%; padding: 24px;
        }
        .modal-box h3 { color: var(--primary-color); margin-bottom: 10px; }
        .modal-actions { display: flex; gap: 10px; justify-content: flex-end; margin-top: 18px; flex-wrap: wrap; }
        .ip-badge {
            display: inline-block; padding: 6px 12px; border-radius: 6px;
            background: var(--background-color); border: 1px solid var(--border-color);
            font-family: monospace; font-size: 1rem; margin: 8px 0;
        }
        #toast {
            position: fixed; bottom: 20px; left: 50%; transform: translateX(-50%);
            background: #323232; color: #fff; padding: 10px 18px; border-radius: 6px;
            font-size: 0.9rem; z-index: 1100; display: none;
        }
    </style>
</head>
<body>
<header>
    <h1>Smart Aquarium Control</h1>
    <p>Initial Setup &amp; Quick Access</p>
</header>

<div class="container">
    <!-- Landing View -->
    <div id="landingView" class="card">
        <h2>Welcome</h2>
        <p class="muted">No home Wi-Fi credentials are configured yet. Choose how you would like to proceed:</p>
        <div class="menu-grid">
            <button class="menu-btn primary" onclick="startWizard()">
                <strong>Follow Guided Setup</strong>
                <small>Step-by-step Wi-Fi, access, schedules, sensors &amp; email</small>
            </button>
            <a class="menu-btn" href="/wifiConfig">
                <strong>Wi-Fi Config</strong>
                <small>Connect to your home Wi-Fi or change AP settings</small>
            </a>
            <a class="menu-btn" href="/backuprestore">
                <strong>Backup &amp; Restore</strong>
                <small>Restore all settings from a backup JSON file</small>
            </a>
            <a class="menu-btn" href="/?dashboard=1">
                <strong>Go to Dashboard</strong>
                <small>Open main control dashboard directly over AP</small>
            </a>
        </div>
    </div>

    <!-- Guided Setup Wizard -->
    <div id="wizardView" class="hidden">
        <div class="stepper">
            <div class="step-pill" id="pill1">1. Wi-Fi</div>
            <div class="step-pill" id="pill2">2. Access</div>
            <div class="step-pill" id="pill3">3. Schedules</div>
            <div class="step-pill" id="pill4">4. Sensors</div>
            <div class="step-pill" id="pill5">5. Email</div>
        </div>

        <!-- Step 1: Wi-Fi -->
        <div id="step1" class="card">
            <h3>Step 1: Wi-Fi Configuration</h3>
            <p class="muted">Connect to your home Wi-Fi. The ESP32 AP stays active until setup finishes.</p>
            <div class="form-group">
                <button type="button" class="btn btn-secondary btn-sm" onclick="scanWifi()">Scan Wi-Fi Networks</button>
                <div id="wifiScanList" style="margin-top:10px;"></div>
            </div>
            <div class="row-2">
                <div class="form-group">
                    <label for="wizSsid">Home Wi-Fi SSID</label>
                    <input type="text" id="wizSsid" placeholder="Enter Wi-Fi name">
                </div>
                <div class="form-group">
                    <label for="wizWifiPw">Home Wi-Fi Password</label>
                    <input type="password" id="wizWifiPw" placeholder="Enter Wi-Fi password">
                </div>
            </div>
            <div class="row-2">
                <div class="form-group">
                    <label for="wizApSsid">AP SSID (Optional)</label>
                    <input type="text" id="wizApSsid" placeholder="Leave blank to keep current">
                </div>
                <div class="form-group">
                    <label for="wizApPw">AP Password (Optional)</label>
                    <input type="password" id="wizApPw" placeholder="Leave blank to keep current">
                </div>
            </div>
            <div class="wizard-actions">
                <button type="button" class="btn btn-secondary" onclick="backToLanding()">Cancel</button>
                <div style="display:flex; gap:8px;">
                    <button type="button" class="btn btn-secondary" onclick="goStep(2)">Skip</button>
                    <button type="button" class="btn btn-primary" onclick="saveStep1()">Next</button>
                </div>
            </div>
        </div>

        <!-- Step 2: Device Access Management -->
        <div id="step2" class="card hidden">
            <h3>Step 2: Device Access Management</h3>
            <p class="muted">Set login credentials and optional trusted IPs that bypass login.</p>
            <div class="row-2">
                <div class="form-group">
                    <label for="wizAuthUser">Username</label>
                    <input type="text" id="wizAuthUser" placeholder="Leave blank to keep default">
                </div>
                <div class="form-group">
                    <label for="wizAuthPass">Password</label>
                    <input type="password" id="wizAuthPass" placeholder="Leave blank to keep default">
                </div>
            </div>
            <div class="form-group">
                <label>IP Allowlist (Optional)</label>
                <div class="row-2" style="margin-bottom:8px;">
                    <input type="text" id="wizIpAddr" placeholder="e.g. 192.168.1.50">
                    <div style="display:flex; gap:8px;">
                        <input type="text" id="wizIpNote" placeholder="Note (e.g. Phone)">
                        <button type="button" class="btn btn-secondary btn-sm" onclick="addAllowIp()">Add</button>
                    </div>
                </div>
                <div id="wizIpList"></div>
            </div>
            <div class="wizard-actions">
                <button type="button" class="btn btn-secondary" onclick="goStep(1)">Back</button>
                <div style="display:flex; gap:8px;">
                    <button type="button" class="btn btn-secondary" onclick="goStep(3)">Skip</button>
                    <button type="button" class="btn btn-primary" onclick="saveStep2()">Next</button>
                </div>
            </div>
        </div>

        <!-- Step 3: Schedules -->
        <div id="step3" class="card hidden">
            <h3>Step 3: Relay Schedules</h3>
            <p class="muted">Add one or more daily schedules now, or skip to configure later.</p>
            <div class="row-2">
                <div class="form-group">
                    <label for="wizSchedRelay">Relay</label>
                    <select id="wizSchedRelay">
                        <option value="1">Relay 1 (Wave Maker)</option>
                        <option value="2">Relay 2 (Main Light)</option>
                        <option value="3">Relay 3 (Air Pump)</option>
                    </select>
                </div>
                <div class="form-group">
                    <label>Active Days</label>
                    <div class="days-grid" id="wizDays">
                        <label class="day-chip"><input type="checkbox" value="0" checked>Sun</label>
                        <label class="day-chip"><input type="checkbox" value="1" checked>Mon</label>
                        <label class="day-chip"><input type="checkbox" value="2" checked>Tue</label>
                        <label class="day-chip"><input type="checkbox" value="3" checked>Wed</label>
                        <label class="day-chip"><input type="checkbox" value="4" checked>Thu</label>
                        <label class="day-chip"><input type="checkbox" value="5" checked>Fri</label>
                        <label class="day-chip"><input type="checkbox" value="6" checked>Sat</label>
                    </div>
                </div>
            </div>
            <div class="row-2">
                <div class="form-group">
                    <label for="wizOnTime">On Time</label>
                    <input type="time" id="wizOnTime" value="09:00">
                </div>
                <div class="form-group">
                    <label for="wizOffTime">Off Time</label>
                    <input type="time" id="wizOffTime" value="18:00">
                </div>
            </div>
            <button type="button" class="btn btn-secondary btn-sm" onclick="addScheduleItem()">+ Add Schedule</button>
            <div id="wizSchedList" style="margin-top:12px;"></div>
            <div class="wizard-actions">
                <button type="button" class="btn btn-secondary" onclick="goStep(2)">Back</button>
                <div style="display:flex; gap:8px;">
                    <button type="button" class="btn btn-secondary" onclick="goStep(4)">Skip</button>
                    <button type="button" class="btn btn-primary" onclick="goStep(4)">Next</button>
                </div>
            </div>
        </div>

        <!-- Step 4: Sensor Settings -->
        <div id="step4" class="card hidden">
            <h3>Step 4: Sensor Settings</h3>
            <p class="muted">Enable temperature sensors and set calibration offsets (-10.0 to +10.0 &deg;C).</p>
            <div class="row-2">
                <div>
                    <div class="checkbox-row">
                        <input type="checkbox" id="wizIntEn" checked>
                        <label for="wizIntEn" style="margin:0;">Enable Water Sensor</label>
                    </div>
                    <div class="form-group">
                        <label for="wizIntOff">Water Offset (&deg;C)</label>
                        <input type="number" id="wizIntOff" step="0.1" min="-10" max="10" value="0.0">
                    </div>
                </div>
                <div>
                    <div class="checkbox-row">
                        <input type="checkbox" id="wizExtEn" checked>
                        <label for="wizExtEn" style="margin:0;">Enable Ambient Sensor</label>
                    </div>
                    <div class="form-group">
                        <label for="wizExtOff">Ambient Offset (&deg;C)</label>
                        <input type="number" id="wizExtOff" step="0.1" min="-10" max="10" value="0.0">
                    </div>
                </div>
            </div>
            <div class="wizard-actions">
                <button type="button" class="btn btn-secondary" onclick="goStep(3)">Back</button>
                <div style="display:flex; gap:8px;">
                    <button type="button" class="btn btn-secondary" onclick="goStep(5)">Skip</button>
                    <button type="button" class="btn btn-primary" onclick="saveStep4()">Next</button>
                </div>
            </div>
        </div>

        <!-- Step 5: Email Settings -->
        <div id="step5" class="card hidden">
            <h3>Step 5: Email Alert Settings</h3>
            <p class="muted">Configure SMTP alerts, or skip to keep defaults.</p>
            <div class="checkbox-row">
                <input type="checkbox" id="wizEmailEn" checked>
                <label for="wizEmailEn" style="margin:0;">Enable Email Alerts</label>
            </div>
            <div class="form-group">
                <label for="wizSender">Sender Gmail Address</label>
                <input type="text" id="wizSender" placeholder="sender@gmail.com">
            </div>
            <div class="form-group">
                <label for="wizSenderPw">App Password</label>
                <input type="password" id="wizSenderPw" placeholder="16-char app password">
            </div>
            <div class="form-group">
                <label for="wizRecipient">Recipient Email</label>
                <input type="text" id="wizRecipient" placeholder="recipient@example.com">
            </div>
            <div class="wizard-actions">
                <button type="button" class="btn btn-secondary" onclick="goStep(4)">Back</button>
                <div style="display:flex; gap:8px;">
                    <button type="button" class="btn btn-secondary" onclick="openFinishModal()">Skip</button>
                    <button type="button" class="btn btn-success" onclick="saveStep5()">Finish</button>
                </div>
            </div>
        </div>
    </div>
</div>

<!-- Completion Modal -->
<div id="finishModal" class="modal-backdrop hidden">
    <div class="modal-box">
        <h3>Setup Complete</h3>
        <p id="finishMsg" class="muted">Checking connected Wi-Fi IP address...</p>
        <div id="finishIpBox" class="ip-badge hidden"></div>
        <div class="modal-actions">
            <button type="button" class="btn btn-secondary" onclick="closeAndReboot()">Close</button>
            <button type="button" id="goToIpBtn" class="btn btn-primary hidden" onclick="goToIpAndReboot()">Go to IP Address</button>
        </div>
    </div>
</div>

<div id="toast"></div>

<script>
    let currentStep = 1;
    let allowList = [];
    let allowListDirty = false;
    let connectedIp = '';
    let wifiPollTimer = null;

    function showToast(msg) {
        const t = document.getElementById('toast');
        t.textContent = msg;
        t.style.display = 'block';
        setTimeout(() => { t.style.display = 'none'; }, 3000);
    }

    function startWizard() {
        document.getElementById('landingView').classList.add('hidden');
        document.getElementById('wizardView').classList.remove('hidden');
        goStep(1);
    }

    function backToLanding() {
        document.getElementById('wizardView').classList.add('hidden');
        document.getElementById('landingView').classList.remove('hidden');
    }

    function goStep(step) {
        currentStep = step;
        for (let i = 1; i <= 5; i++) {
            document.getElementById('step' + i).classList.toggle('hidden', i !== step);
            const pill = document.getElementById('pill' + i);
            pill.classList.toggle('active', i === step);
            pill.classList.toggle('done', i < step);
        }
        if (step === 2) loadAllowlist();
        if (step === 3) loadSchedules();
        if (step === 4) loadCalibration();
        if (step === 5) loadEmailConfig();
    }

    async function scanWifi() {
        const list = document.getElementById('wifiScanList');
        list.innerHTML = '<p class="muted">Scanning...</p>';
        try {
            const res = await fetch('/api/wifi/scan');
            const nets = await res.json();
            list.innerHTML = '';
            nets.forEach(n => {
                const div = document.createElement('div');
                div.className = 'wifi-item';
                div.innerHTML = `<span>${n.ssid}</span><span>${n.rssi} dBm</span>`;
                div.onclick = () => { document.getElementById('wizSsid').value = n.ssid; };
                list.appendChild(div);
            });
            if (nets.length === 0) list.innerHTML = '<p class="muted">No networks found.</p>';
        } catch (e) {
            list.innerHTML = '<p class="muted">Scan failed.</p>';
        }
    }

    async function saveStep1() {
        const ssid = document.getElementById('wizSsid').value.trim();
        const password = document.getElementById('wizWifiPw').value;
        const apSsid = document.getElementById('wizApSsid').value.trim();
        const apPassword = document.getElementById('wizApPw').value;
        const payload = {};
        if (ssid.length > 0) {
            payload.ssid = ssid;
            payload.password = password;
        }
        if (apSsid.length > 0) {
            payload.apSsid = apSsid;
            payload.apPassword = apPassword;
        }
        if (Object.keys(payload).length === 0) {
            showToast('Enter Wi-Fi SSID or click Skip');
            return;
        }
        try {
            const res = await fetch('/api/wifi/config', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify(payload)
            });
            if (!res.ok) throw new Error();
            showToast('Wi-Fi saved (connecting in background)');
            goStep(2);
        } catch (e) {
            showToast('Failed to save Wi-Fi config');
        }
    }

    async function loadAllowlist() {
        try {
            const res = await fetch('/api/ipAllowlist');
            allowList = await res.json();
            allowListDirty = false;
            renderAllowlist();
        } catch (e) {}
    }

    function renderAllowlist() {
        const el = document.getElementById('wizIpList');
        el.innerHTML = '';
        allowList.forEach((item, idx) => {
            const row = document.createElement('div');
            row.className = 'list-item';
            row.innerHTML = `<span><strong>${item.ip}</strong> ${item.note ? '(' + item.note + ')' : ''}</span>
                <button type="button" class="btn btn-secondary btn-sm" onclick="removeAllowIp(${idx})">Remove</button>`;
            el.appendChild(row);
        });
    }

    function addAllowIp() {
        const ip = document.getElementById('wizIpAddr').value.trim();
        const note = document.getElementById('wizIpNote').value.trim();
        if (!ip) return;
        allowList.push({ ip, note });
        allowListDirty = true;
        document.getElementById('wizIpAddr').value = '';
        document.getElementById('wizIpNote').value = '';
        renderAllowlist();
    }

    function removeAllowIp(idx) {
        allowList.splice(idx, 1);
        allowListDirty = true;
        renderAllowlist();
    }

    async function saveStep2() {
        const username = document.getElementById('wizAuthUser').value.trim();
        const password = document.getElementById('wizAuthPass').value;
        try {
            if (username.length > 0 && password.length > 0) {
                const res = await fetch('/api/authConfig', {
                    method: 'POST',
                    headers: { 'Content-Type': 'application/json' },
                    body: JSON.stringify({ username, password })
                });
                if (!res.ok) throw new Error();
            }
            if (allowListDirty) {
                const res = await fetch('/api/ipAllowlist', {
                    method: 'POST',
                    headers: { 'Content-Type': 'application/json' },
                    body: JSON.stringify(allowList)
                });
                if (!res.ok) throw new Error();
            }
            showToast('Access settings saved');
            goStep(3);
        } catch (e) {
            showToast('Failed to save access settings');
        }
    }

    async function loadSchedules() {
        try {
            const res = await fetch('/schedules');
            const list = await res.json();
            const el = document.getElementById('wizSchedList');
            el.innerHTML = '';
            const pad = n => String(n).padStart(2, '0');
            list.forEach(s => {
                const row = document.createElement('div');
                row.className = 'list-item';
                row.innerHTML = `<span>Relay ${s.relay}: ${pad(s.onHour)}:${pad(s.onMinute)} &rarr; ${pad(s.offHour)}:${pad(s.offMinute)}</span>`;
                el.appendChild(row);
            });
        } catch (e) {}
    }

    async function addScheduleItem() {
        const relay = parseInt(document.getElementById('wizSchedRelay').value, 10);
        const onTime = document.getElementById('wizOnTime').value;
        const offTime = document.getElementById('wizOffTime').value;
        const days = Array.from(document.querySelectorAll('#wizDays input')).map(cb => cb.checked);
        try {
            const res = await fetch('/schedule/add', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({ relay, onTime, offTime, days })
            });
            const data = await res.json();
            if (!res.ok) throw new Error(data.error || 'Error');
            showToast('Schedule added');
            loadSchedules();
        } catch (e) {
            showToast(e.message || 'Failed to add schedule');
        }
    }

    async function loadCalibration() {
        try {
            const res = await fetch('/calibration/settings');
            const d = await res.json();
            document.getElementById('wizIntEn').checked = d.internalEnabled;
            document.getElementById('wizExtEn').checked = d.externalEnabled;
            document.getElementById('wizIntOff').value = d.internalOffset;
            document.getElementById('wizExtOff').value = d.externalOffset;
        } catch (e) {}
    }

    async function saveStep4() {
        const payload = {
            internalEnabled: document.getElementById('wizIntEn').checked,
            externalEnabled: document.getElementById('wizExtEn').checked,
            internalOffset: parseFloat(document.getElementById('wizIntOff').value) || 0,
            externalOffset: parseFloat(document.getElementById('wizExtOff').value) || 0
        };
        try {
            const res = await fetch('/calibration/save', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify(payload)
            });
            if (!res.ok) throw new Error();
            showToast('Sensor settings saved');
            goStep(5);
        } catch (e) {
            showToast('Failed to save sensor settings');
        }
    }

    async function loadEmailConfig() {
        try {
            const res = await fetch('/api/emailConfig');
            const d = await res.json();
            document.getElementById('wizEmailEn').checked = d.enabled;
            document.getElementById('wizSender').value = d.senderAccount || '';
            document.getElementById('wizSenderPw').value = d.senderPassword || '';
            document.getElementById('wizRecipient').value = d.recipient || '';
        } catch (e) {}
    }

    async function saveStep5() {
        const payload = {
            enabled: document.getElementById('wizEmailEn').checked,
            senderAccount: document.getElementById('wizSender').value.trim(),
            senderPassword: document.getElementById('wizSenderPw').value,
            recipient: document.getElementById('wizRecipient').value.trim()
        };
        try {
            const res = await fetch('/api/emailConfig', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify(payload)
            });
            if (!res.ok) throw new Error();
            openFinishModal();
        } catch (e) {
            showToast('Failed to save email settings');
        }
    }

    function openFinishModal() {
        document.getElementById('finishModal').classList.remove('hidden');
        pollConnectedIp();
        wifiPollTimer = setInterval(pollConnectedIp, 2000);
    }

    async function pollConnectedIp() {
        try {
            const res = await fetch('/api/wifi/status');
            const d = await res.json();
            const msg = document.getElementById('finishMsg');
            const box = document.getElementById('finishIpBox');
            const btn = document.getElementById('goToIpBtn');
            if (d.status === 'connected' && d.ip) {
                connectedIp = d.ip;
                msg.textContent = 'Connected to home Wi-Fi! Clicking either button below will restart the ESP32 in the background.';
                box.textContent = 'http://' + d.ip + '/';
                box.classList.remove('hidden');
                btn.classList.remove('hidden');
                if (wifiPollTimer) { clearInterval(wifiPollTimer); wifiPollTimer = null; }
            } else if (d.status === 'failed') {
                msg.textContent = 'Home Wi-Fi connection failed or was not configured. Clicking Close will restart the ESP32.';
                box.classList.add('hidden');
                btn.classList.add('hidden');
            } else {
                msg.textContent = 'Connecting to home Wi-Fi... You can wait a moment for the IP or click Close to reboot now.';
            }
        } catch (e) {}
    }

    function triggerBackgroundReboot() {
        try {
            fetch('/api/reboot', { method: 'POST', keepalive: true });
        } catch (e) {}
    }

    function goToIpAndReboot() {
        if (wifiPollTimer) clearInterval(wifiPollTimer);
        triggerBackgroundReboot();
        if (connectedIp) {
            setTimeout(() => { window.location.href = 'http://' + connectedIp + '/'; }, 600);
        }
    }

    function closeAndReboot() {
        if (wifiPollTimer) clearInterval(wifiPollTimer);
        triggerBackgroundReboot();
        document.getElementById('finishMsg').textContent = 'Restarting ESP32 in the background... You may now switch to your home Wi-Fi.';
        document.getElementById('goToIpBtn').classList.add('hidden');
    }
</script>
</body>
</html>
)html";

#endif
