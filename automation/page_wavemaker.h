#ifndef PAGE_WAVEMAKER_H
#define PAGE_WAVEMAKER_H

const char wavemakerPage[] PROGMEM = R"html(
<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Wavemaker Control</title>
    <link rel="icon" type="image/png" href="/favicon.png">
    <script src="/theme.js"></script>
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
            --surface-alt: #f8f9fa;
            --border-color: #ddd;
            --border-radius: 8px;
            --shadow: 0 2px 10px rgba(0,0,0,0.1);
            --transition: all 0.3s ease;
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
            --surface-alt: #2C2C2C;
            --border-color: #444;
            --shadow: 0 2px 10px rgba(0,0,0,0.5);
        }

        * { box-sizing: border-box; margin: 0; padding: 0; }
        body {
            font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif;
            background-color: var(--background-color);
            color: var(--text-color);
            line-height: 1.6;
            padding-bottom: 40px;
        }
        header {
            background: linear-gradient(135deg, var(--primary-color), var(--primary-dark));
            color: white;
            padding: 20px;
            text-align: center;
            box-shadow: 0 2px 10px rgba(0,0,0,0.1);
            position: relative;
            z-index: 10;
            margin-bottom: 30px;
        }
        header h1 { margin: 0; font-size: 2rem; letter-spacing: 0.5px; }
        header p { margin: 5px 0 0; opacity: 0.85; font-size: 0.95rem; }
        .container {
            padding: 20px;
            max-width: 1200px;
            margin: auto;
        }
        .button {
            display: inline-block;
            padding: 12px 24px;
            background-color: var(--primary-color);
            color: white;
            text-decoration: none;
            border-radius: var(--border-radius);
            margin: 5px 0 20px 0;
            transition: var(--transition);
            border: none;
            cursor: pointer;
            font-size: 1rem;
            font-weight: 500;
            box-shadow: var(--shadow);
            text-align: center;
        }
        .button:hover {
            background-color: var(--primary-dark);
            transform: translateY(-2px);
            box-shadow: 0 4px 10px rgba(0,0,0,0.15);
        }
        .header-actions {
            margin-bottom: 20px;
            overflow: hidden;
            display: flex;
            justify-content: space-between;
            align-items: center;
            flex-wrap: wrap;
            gap: 10px;
        }
        .card {
            background: var(--card-color);
            border-radius: var(--border-radius);
            box-shadow: var(--shadow);
            padding: 25px;
            margin-bottom: 25px;
            transition: var(--transition);
        }
        .card:hover { box-shadow: 0 5px 15px rgba(0,0,0,0.15); }
        .card h3 {
            color: var(--primary-color);
            font-size: 1.4rem;
            border-bottom: 2px solid var(--primary-light);
            padding-bottom: 10px;
            margin-bottom: 20px;
        }
        .switch-container {
            display: flex;
            align-items: center;
            justify-content: space-between;
            padding: 15px;
            background: var(--surface-alt);
            border-radius: var(--border-radius);
            margin-bottom: 20px;
            border: 1px solid var(--border-color);
        }
        .switch {
            position: relative;
            display: inline-block;
            width: 58px;
            height: 32px;
            flex-shrink: 0;
        }
        .switch input { opacity: 0; width: 0; height: 0; }
        .slider {
            position: absolute;
            cursor: pointer;
            inset: 0;
            background-color: #ccc;
            transition: .35s;
            border-radius: 32px;
        }
        [data-theme="dark"] .slider { background-color: #555; }
        .slider:before {
            position: absolute;
            content: "";
            height: 24px;
            width: 24px;
            left: 4px;
            bottom: 4px;
            background-color: white;
            transition: .35s;
            border-radius: 50%;
        }
        input:checked + .slider { background-color: var(--success-color); }
        input:checked + .slider:before { transform: translateX(26px); }

        .form-grid {
            display: grid;
            grid-template-columns: 1fr 1fr;
            gap: 18px;
            margin-bottom: 18px;
        }
        .form-group {
            display: flex;
            flex-direction: column;
        }
        .form-group label {
            font-size: 0.92rem;
            font-weight: 600;
            color: var(--text-color);
            margin-bottom: 6px;
        }
        .form-group small {
            font-size: 0.82rem;
            color: var(--text-light);
            margin-top: 4px;
        }
        .form-group input[type=time],
        .form-group input[type=number] {
            width: 100%;
            padding: 12px;
            border: 1px solid var(--border-color);
            border-radius: var(--border-radius);
            font-size: 1rem;
            background-color: var(--card-color);
            color: var(--text-color);
            transition: var(--transition);
        }
        [data-theme="dark"] .form-group input[type=time],
        [data-theme="dark"] .form-group input[type=number] {
            background-color: #333;
            color: white;
            border-color: #555;
        }
        .form-group input:focus {
            outline: none;
            border-color: var(--primary-color);
            box-shadow: 0 0 0 3px var(--primary-light);
        }

        .info-note {
            background-color: rgba(33, 150, 243, 0.1);
            color: var(--text-color);
            padding: 12px 15px;
            border-radius: var(--border-radius);
            margin-bottom: 18px;
            font-size: 0.93rem;
            border-left: 4px solid var(--primary-color);
        }
        .info-note.warn {
            background-color: rgba(244, 67, 54, 0.12);
            border-left-color: var(--error-color);
            color: var(--error-color);
        }

        .save-btn {
            width: 100%;
            padding: 14px;
            background: var(--primary-color);
            color: white;
            border: none;
            border-radius: var(--border-radius);
            font-size: 1.05rem;
            font-weight: 600;
            cursor: pointer;
            transition: var(--transition);
            box-shadow: var(--shadow);
        }
        .save-btn:hover { background: var(--primary-dark); transform: translateY(-2px); box-shadow: 0 4px 15px rgba(0,0,0,0.2); }
        .save-btn:active { transform: translateY(1px); }

        .changed-indicator {
            background-color: #fff3cd !important;
            border-left: 4px solid var(--warning-color) !important;
        }
        [data-theme="dark"] .changed-indicator {
            background-color: rgba(255, 193, 7, 0.14) !important;
            border-left: 4px solid var(--warning-color) !important;
        }
        .save-btn.changes-pending {
            background-color: var(--warning-color) !important;
            color: #333 !important;
            animation: pulse 2s infinite;
        }
        @keyframes pulse {
            0% { transform: scale(1); }
            50% { transform: scale(1.02); }
            100% { transform: scale(1); }
        }

        .slots-header {
            display: flex;
            justify-content: space-between;
            align-items: center;
            gap: 10px;
            flex-wrap: wrap;
            border-bottom: 2px solid var(--primary-light);
            padding-bottom: 10px;
            margin-bottom: 16px;
        }
        .slots-header h3 {
            border-bottom: none;
            padding-bottom: 0;
            margin-bottom: 0;
        }
        .badge {
            display: inline-block;
            padding: 4px 12px;
            border-radius: 999px;
            font-size: 0.82rem;
            font-weight: 600;
            background: rgba(25, 118, 210, 0.14);
            color: var(--primary-color);
        }
        .slots-grid {
            display: flex;
            flex-wrap: wrap;
            gap: 8px;
        }
        .slot-pill {
            padding: 6px 12px;
            border-radius: 6px;
            background-color: var(--surface-alt);
            border: 1px solid var(--border-color);
            font-size: 0.9rem;
            font-weight: 500;
            font-variant-numeric: tabular-nums;
        }
        .empty-slots {
            color: var(--text-light);
            font-size: 0.95rem;
        }

        #toast {
            position: fixed;
            bottom: 28px;
            left: 50%;
            transform: translateX(-50%) translateY(80px);
            background: #323232;
            color: white;
            padding: 12px 28px;
            border-radius: 24px;
            font-size: 0.95rem;
            opacity: 0;
            transition: all 0.35s ease;
            z-index: 1000;
            pointer-events: none;
        }
        #toast.show { opacity: 1; transform: translateX(-50%) translateY(0); }
        #toast.success { background: var(--success-color); }
        #toast.error { background: var(--error-color); }

        @media (max-width: 768px) {
            .container { padding: 10px; }
            .card { padding: 18px; }
            .form-grid { grid-template-columns: 1fr; }
            [data-theme="dark"] {
                --background-color: #000000;
                --card-color: #000000;
                --surface-alt: #000000;
            }
            [data-theme="dark"] .slot-pill,
            [data-theme="dark"] .switch-container {
                background-color: #000000 !important;
                border-color: #222 !important;
            }
        }
    </style>
</head>
<body>
    <header>
        <h1>Wavemaker Control</h1>
        <p>Configure periodic interval runs within an active daily time window</p>
    </header>
    <div class="container">
        <div class="header-actions">
            <button onclick="goBack()" class="button">Back to Device Settings</button>
        </div>

        <div class="card" id="wmCard">
            <h3>Periodic Interval Configuration</h3>
            <div class="switch-container">
                <div>
                    <strong style="font-size: 1.05rem;">Enable Wavemaker Interval Schedule</strong>
                    <p style="margin: 0; font-size: 0.88rem; color: var(--text-light);">Automatically cycles Relay 1 (WaveMaker) inside the allowed window</p>
                </div>
                <label class="switch">
                    <input type="checkbox" id="wmEnabled">
                    <span class="slider"></span>
                </label>
            </div>

            <div class="form-grid">
                <div class="form-group">
                    <label for="startTime">Start Time (Allowed Window Start)</label>
                    <input type="time" id="startTime" value="10:00">
                </div>
                <div class="form-group">
                    <label for="endTime">End Time (Allowed Window End)</label>
                    <input type="time" id="endTime" value="22:00">
                </div>
                <div class="form-group">
                    <label for="activationMinutes">Activation Duration (Minutes)</label>
                    <input type="number" id="activationMinutes" min="1" max="1440" value="5">
                    <small>How long the wavemaker runs each cycle (e.g. 5 min)</small>
                </div>
                <div class="form-group">
                    <label for="intervalMinutes">Interval Duration (Minutes)</label>
                    <input type="number" id="intervalMinutes" min="1" max="1440" value="60">
                    <small id="intervalHint">Wait time after cycle stops before starting next cycle (60 min = 1h 0m)</small>
                </div>
            </div>

            <div id="previewBox" class="info-note">Loading Wavemaker schedule...</div>
            <button id="saveWmBtn" class="save-btn" onclick="saveWavemakerConfig()">Save Settings</button>
        </div>

        <div class="card">
            <div class="slots-header">
                <h3>Stored Cycle Schedule</h3>
                <span class="badge" id="slotCountBadge">--</span>
            </div>
            <p style="font-size: 0.9rem; color: var(--text-light); margin-bottom: 14px;">
                These exact ON/OFF cycle timings are precomputed on Save and persisted on the ESP32 so power loss does not disrupt cycle timing.
            </p>
            <div id="slotsContainer" class="slots-grid"></div>
        </div>
    </div>
    <div id="toast"></div>
    <script>
        let savedSnapshot = '';

        function showToast(msg, type) {
            const t = document.getElementById('toast');
            t.textContent = msg;
            t.className = 'show ' + (type || '');
            setTimeout(() => { t.className = ''; }, 3000);
        }

        function getSnapshot() {
            return JSON.stringify([
                document.getElementById('wmEnabled').checked,
                document.getElementById('startTime').value,
                document.getElementById('endTime').value,
                document.getElementById('activationMinutes').value,
                document.getElementById('intervalMinutes').value
            ]);
        }

        function hasUnsavedChanges() {
            return savedSnapshot !== '' && getSnapshot() !== savedSnapshot;
        }

        function fmtMinToHm(mins) {
            const m = parseInt(mins, 10);
            if (isNaN(m) || m <= 0) return '0m';
            const h = Math.floor(m / 60);
            const r = m % 60;
            return h > 0 ? `${m} min = ${h}h ${r}m` : `${m} min`;
        }

        function fmtMinOfDay(minOfDay) {
            const m = ((minOfDay % 1440) + 1440) % 1440;
            return String(Math.floor(m / 60)).padStart(2, '0') + ':' + String(m % 60).padStart(2, '0');
        }

        function previewCycleMath() {
            const act = parseInt(document.getElementById('activationMinutes').value, 10);
            const ivl = parseInt(document.getElementById('intervalMinutes').value, 10);
            const hint = document.getElementById('intervalHint');
            if (hint) {
                hint.textContent = 'Wait time after cycle stops before starting next cycle (' + fmtMinToHm(ivl) + ')';
            }

            const box = document.getElementById('previewBox');
            const st = document.getElementById('startTime').value;
            const en = document.getElementById('endTime').value;
            if (!st || !en || isNaN(act) || isNaN(ivl) || act < 1 || ivl < 1) {
                box.className = 'info-note warn';
                box.textContent = 'Enter valid Start Time, End Time, Activation Duration (>= 1 min), and Interval Duration (>= 1 min).';
                return;
            }
            const [sh, sm] = st.split(':').map(Number);
            const [eh, em] = en.split(':').map(Number);
            const startMin = sh * 60 + sm;
            const endMin = eh * 60 + em;
            if (startMin === endMin) {
                box.className = 'info-note warn';
                box.textContent = 'Start Time and End Time cannot be identical.';
                return;
            }
            const windowLen = endMin > startMin ? (endMin - startMin) : ((1440 - startMin) + endMin);
            const step = act + ivl;
            const cycles = Math.ceil(windowLen / step);
            if (cycles > 240) {
                box.className = 'info-note warn';
                box.textContent = `Preview produces ${cycles} cycles (maximum 240 per day). Increase interval or activation duration, or narrow the time window.`;
                return;
            }
            const firstEnd = fmtMinOfDay(startMin + Math.min(act, windowLen));
            const secondStart = step < windowLen ? fmtMinOfDay(startMin + step) : null;
            box.className = 'info-note';
            let summary = `Window ${st} -> ${en}: ${cycles} cycle${cycles === 1 ? '' : 's'} (First: ${st} - ${firstEnd}`;
            if (secondStart) {
                const secondEnd = fmtMinOfDay(startMin + step + Math.min(act, windowLen - step));
                summary += `, Next: ${secondStart} - ${secondEnd}`;
            }
            summary += '). Click Save to store timings on ESP32.';
            box.textContent = summary;
        }

        function updateDirtyUI() {
            const card = document.getElementById('wmCard');
            const btn = document.getElementById('saveWmBtn');
            const dirty = hasUnsavedChanges();
            if (card) card.classList.toggle('changed-indicator', dirty);
            if (btn) {
                btn.classList.toggle('changes-pending', dirty);
                btn.textContent = dirty ? 'Save Changes' : 'Save Settings';
            }
            previewCycleMath();
        }

        function renderStoredSlots(data) {
            const badge = document.getElementById('slotCountBadge');
            const container = document.getElementById('slotsContainer');
            const slots = Array.isArray(data.slots) ? data.slots : [];
            badge.textContent = data.enabled ? `${slots.length} Stored Cycle${slots.length === 1 ? '' : 's'}` : `Disabled (${slots.length} Computed)`;
            container.innerHTML = '';
            if (slots.length === 0) {
                const p = document.createElement('p');
                p.className = 'empty-slots';
                p.textContent = 'No stored cycles.';
                container.appendChild(p);
                return;
            }
            slots.forEach((slotText, idx) => {
                const el = document.createElement('span');
                el.className = 'slot-pill';
                el.textContent = `#${idx + 1}: ${slotText}`;
                container.appendChild(el);
            });
        }

        function loadWavemakerConfig() {
            fetch('/api/wavemaker')
                .then(res => {
                    if (!res.ok) throw new Error('HTTP ' + res.status);
                    return res.json();
                })
                .then(data => {
                    document.getElementById('wmEnabled').checked = !!data.enabled;
                    document.getElementById('startTime').value = String(data.startHour ?? 10).padStart(2, '0') + ':' + String(data.startMinute ?? 0).padStart(2, '0');
                    document.getElementById('endTime').value = String(data.endHour ?? 22).padStart(2, '0') + ':' + String(data.endMinute ?? 0).padStart(2, '0');
                    document.getElementById('activationMinutes').value = data.activationMinutes ?? 5;
                    document.getElementById('intervalMinutes').value = data.intervalMinutes ?? 60;
                    savedSnapshot = getSnapshot();
                    updateDirtyUI();
                    renderStoredSlots(data);
                })
                .catch(err => {
                    showToast('Failed to load Wavemaker settings: ' + err.message, 'error');
                });
        }

        function saveWavemakerConfig() {
            const st = document.getElementById('startTime').value;
            const en = document.getElementById('endTime').value;
            const act = parseInt(document.getElementById('activationMinutes').value, 10);
            const ivl = parseInt(document.getElementById('intervalMinutes').value, 10);
            if (!st || !en || isNaN(act) || isNaN(ivl) || act < 1 || ivl < 1) {
                showToast('Please enter valid window times and durations (>= 1 min)', 'error');
                return;
            }
            const [sh, sm] = st.split(':').map(Number);
            const [eh, em] = en.split(':').map(Number);

            fetch('/api/wavemaker', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({
                    enabled: document.getElementById('wmEnabled').checked,
                    startHour: sh,
                    startMinute: sm,
                    endHour: eh,
                    endMinute: em,
                    activationMinutes: act,
                    intervalMinutes: ivl
                })
            })
            .then(async res => {
                const d = await res.json().catch(() => ({}));
                if (!res.ok) throw new Error(d.error || ('HTTP ' + res.status));
                return d;
            })
            .then(() => {
                showToast('Wavemaker settings calculated and saved', 'success');
                loadWavemakerConfig();
            })
            .catch(err => {
                showToast('Failed to save: ' + err.message, 'error');
            });
        }

        function goBack() {
            if (hasUnsavedChanges() && !confirm('You have unsaved changes. Are you sure you want to leave?')) {
                return;
            }
            window.history.back();
        }

        ['wmEnabled', 'startTime', 'endTime', 'activationMinutes', 'intervalMinutes'].forEach(id => {
            const el = document.getElementById(id);
            el.addEventListener('input', updateDirtyUI);
            el.addEventListener('change', updateDirtyUI);
        });

        window.addEventListener('beforeunload', (e) => {
            if (hasUnsavedChanges()) {
                e.preventDefault();
                e.returnValue = '';
            }
        });

        document.addEventListener('DOMContentLoaded', loadWavemakerConfig);
    </script>
</body>
</html>
)html";

#endif // PAGE_WAVEMAKER_H
