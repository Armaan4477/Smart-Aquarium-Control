#ifndef PAGE_FEEDING_CTRL_H
#define PAGE_FEEDING_CTRL_H

const char feedingCtrlPage[] PROGMEM = R"html(
<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Feeding Control</title>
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
        .card-header {
            display: flex;
            justify-content: space-between;
            align-items: center;
            gap: 10px;
            flex-wrap: wrap;
            border-bottom: 2px solid var(--primary-light);
            padding-bottom: 10px;
            margin-bottom: 20px;
        }
        .card-header h3 {
            color: var(--primary-color);
            font-size: 1.4rem;
            margin: 0;
        }
        .badge {
            display: inline-block;
            padding: 4px 12px;
            border-radius: 999px;
            font-size: 0.85rem;
            font-weight: 600;
            background: rgba(25, 118, 210, 0.14);
            color: var(--primary-color);
        }
        .badge.custom {
            background: rgba(255, 152, 0, 0.16);
            color: #e65100;
        }
        [data-theme="dark"] .badge.custom {
            color: #ffb74d;
        }

        .slider-box {
            padding: 18px;
            background: var(--surface-alt);
            border: 1px solid var(--border-color);
            border-radius: var(--border-radius);
            margin-bottom: 20px;
        }
        .slider-header {
            display: flex;
            justify-content: space-between;
            align-items: center;
            margin-bottom: 14px;
            gap: 10px;
            flex-wrap: wrap;
        }
        .slider-header label {
            font-size: 0.95rem;
            font-weight: 600;
            color: var(--text-color);
        }
        .slider-readout {
            font-size: 1.2rem;
            font-weight: 700;
            color: var(--primary-color);
        }
        .feeding-slider {
            width: 100%;
            height: 8px;
            accent-color: var(--primary-color);
            cursor: pointer;
            background: transparent !important;
        }
        .feeding-slider.custom-mode {
            accent-color: var(--text-light);
            opacity: 0.72;
        }
        .stop-ticks {
            display: flex;
            justify-content: space-between;
            margin-top: 10px;
            gap: 6px;
        }
        .tick-btn {
            background: var(--card-color);
            color: var(--text-light);
            border: 1px solid var(--border-color);
            border-radius: 6px;
            padding: 5px 12px;
            font-size: 0.85rem;
            font-weight: 600;
            cursor: pointer;
            transition: var(--transition);
        }
        .tick-btn:hover {
            border-color: var(--primary-color);
            color: var(--primary-color);
        }
        .tick-btn.active {
            background-color: var(--primary-color);
            border-color: var(--primary-color);
            color: #ffffff;
        }

        .form-group {
            display: flex;
            flex-direction: column;
            margin-bottom: 18px;
        }
        .form-group label {
            font-size: 0.92rem;
            font-weight: 600;
            color: var(--text-color);
            margin-bottom: 6px;
        }
        .input-row {
            display: flex;
            align-items: center;
            gap: 10px;
        }
        .input-row input[type=number] {
            flex: 1;
            padding: 12px;
            border: 1px solid var(--border-color);
            border-radius: var(--border-radius);
            font-size: 1rem;
            background-color: var(--card-color);
            color: var(--text-color);
            transition: var(--transition);
        }
        [data-theme="dark"] .input-row input[type=number] {
            background-color: #333;
            color: white;
            border-color: #555;
        }
        .input-row input[type=number]:focus {
            outline: none;
            border-color: var(--primary-color);
            box-shadow: 0 0 0 3px var(--primary-light);
        }
        .input-unit {
            font-size: 0.95rem;
            font-weight: 600;
            color: var(--text-light);
            white-space: nowrap;
        }
        .form-group small {
            font-size: 0.82rem;
            color: var(--text-light);
            margin-top: 6px;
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
            [data-theme="dark"] {
                --background-color: #000000;
                --card-color: #000000;
                --surface-alt: #000000;
            }
            [data-theme="dark"] .slider-box,
            [data-theme="dark"] .tick-btn {
                background-color: #000000 !important;
                border-color: #222 !important;
            }
            [data-theme="dark"] .tick-btn.active {
                background-color: var(--primary-color) !important;
                border-color: var(--primary-color) !important;
            }
        }
    </style>
</head>
<body>
    <header>
        <h1>Feeding Control</h1>
        <p>Configure Feeding Mode pause duration for WaveMaker &amp; Air Pump</p>
    </header>
    <div class="container">
        <div class="header-actions">
            <button onclick="goBack()" class="button">Back to Device Settings</button>
        </div>

        <div class="card" id="feedingCard">
            <div class="card-header">
                <h3>Feeding Mode Duration</h3>
                <span class="badge" id="modeBadge">Preset: 5m</span>
            </div>

            <div class="slider-box">
                <div class="slider-header">
                    <label for="durationSlider">Quick Preset Stop Points</label>
                    <span class="slider-readout" id="sliderReadout">5 min</span>
                </div>
                <input type="range" class="feeding-slider" id="durationSlider" min="0" max="3" step="1" value="0">
                <div class="stop-ticks">
                    <button type="button" class="tick-btn active" data-index="0" onclick="selectPreset(0)">5m</button>
                    <button type="button" class="tick-btn" data-index="1" onclick="selectPreset(1)">10m</button>
                    <button type="button" class="tick-btn" data-index="2" onclick="selectPreset(2)">15m</button>
                    <button type="button" class="tick-btn" data-index="3" onclick="selectPreset(3)">30m</button>
                </div>
            </div>

            <div class="form-group">
                <label for="durationInput">Custom Duration (1 – 30 Minutes)</label>
                <div class="input-row">
                    <input type="number" id="durationInput" min="1" max="30" step="1" value="5" placeholder="Enter minutes (1 - 30)">
                    <span class="input-unit">minutes</span>
                </div>
                <small>Drag the slider to snap to 5m, 10m, 15m, or 30m, or type any custom minute value up to 30m above.</small>
            </div>

            <div id="feedingInfoNote" class="info-note">
                When Feeding Mode is started from the dashboard, WaveMaker (Relay 1) and Air Pump (Relay 3) pause for this duration unless a physical override switch is active.
            </div>

            <button id="saveFeedingBtn" class="save-btn" onclick="saveFeedingConfig()">Save Settings</button>
        </div>
    </div>
    <div id="toast"></div>
    <script>
        const PRESET_STOPS = [5, 10, 15, 30];
        let savedSnapshot = '';

        function showToast(msg, type) {
            const t = document.getElementById('toast');
            t.textContent = msg;
            t.className = 'show ' + (type || '');
            setTimeout(() => { t.className = ''; }, 3000);
        }

        function getSnapshot() {
            return String(document.getElementById('durationInput').value).trim();
        }

        function hasUnsavedChanges() {
            return savedSnapshot !== '' && getSnapshot() !== savedSnapshot;
        }

        function closestPresetIndex(mins) {
            let bestIdx = 0;
            let bestDiff = Math.abs(PRESET_STOPS[0] - mins);
            for (let i = 1; i < PRESET_STOPS.length; i++) {
                const diff = Math.abs(PRESET_STOPS[i] - mins);
                if (diff < bestDiff) {
                    bestDiff = diff;
                    bestIdx = i;
                }
            }
            return bestIdx;
        }

        function parseValidDuration() {
            const raw = document.getElementById('durationInput').value.trim();
            if (!/^\d+$/.test(raw)) return null;
            const n = parseInt(raw, 10);
            if (isNaN(n) || n < 1 || n > 30) return null;
            return n;
        }

        function syncVisualsFromInput() {
            const slider = document.getElementById('durationSlider');
            const readout = document.getElementById('sliderReadout');
            const badge = document.getElementById('modeBadge');
            const note = document.getElementById('feedingInfoNote');
            const tickBtns = document.querySelectorAll('.tick-btn');
            const val = parseValidDuration();

            if (val === null) {
                tickBtns.forEach(b => b.classList.remove('active'));
                slider.classList.add('custom-mode');
                readout.textContent = '-- min';
                badge.textContent = 'Invalid';
                badge.className = 'badge custom';
                note.className = 'info-note warn';
                note.textContent = 'Enter a whole number between 1 and 30 minutes (maximum 30 minutes).';
                return;
            }

            note.className = 'info-note';
            note.textContent = 'When Feeding Mode is started from the dashboard, WaveMaker (Relay 1) and Air Pump (Relay 3) pause for ' + val + ' minute' + (val === 1 ? '' : 's') + ' unless a physical override switch is active.';
            readout.textContent = val + ' min';

            const presetIdx = PRESET_STOPS.indexOf(val);
            if (presetIdx !== -1) {
                slider.value = presetIdx;
                slider.classList.remove('custom-mode');
                tickBtns.forEach((b, i) => b.classList.toggle('active', i === presetIdx));
                badge.textContent = 'Preset: ' + val + 'm';
                badge.className = 'badge';
            } else {
                slider.value = closestPresetIndex(val);
                slider.classList.add('custom-mode');
                tickBtns.forEach(b => b.classList.remove('active'));
                badge.textContent = 'Custom: ' + val + 'm';
                badge.className = 'badge custom';
            }
        }

        function updateDirtyUI() {
            const card = document.getElementById('feedingCard');
            const btn = document.getElementById('saveFeedingBtn');
            const dirty = hasUnsavedChanges();
            if (card) card.classList.toggle('changed-indicator', dirty);
            if (btn) {
                btn.classList.toggle('changes-pending', dirty);
                btn.textContent = dirty ? 'Save Changes' : 'Save Settings';
            }
            syncVisualsFromInput();
        }

        function selectPreset(index) {
            const idx = Math.max(0, Math.min(PRESET_STOPS.length - 1, index));
            document.getElementById('durationSlider').value = idx;
            document.getElementById('durationInput').value = PRESET_STOPS[idx];
            updateDirtyUI();
        }

        function onSliderInput() {
            const idx = parseInt(document.getElementById('durationSlider').value, 10);
            if (!isNaN(idx) && idx >= 0 && idx < PRESET_STOPS.length) {
                document.getElementById('durationInput').value = PRESET_STOPS[idx];
            }
            updateDirtyUI();
        }

        function loadFeedingConfig() {
            fetch('/api/feeding/config')
                .then(res => {
                    if (!res.ok) throw new Error('HTTP ' + res.status);
                    return res.json();
                })
                .then(data => {
                    const dur = Math.max(1, Math.min(30, parseInt(data.durationMinutes ?? 5, 10) || 5));
                    document.getElementById('durationInput').value = dur;
                    savedSnapshot = getSnapshot();
                    updateDirtyUI();
                })
                .catch(err => {
                    showToast('Failed to load Feeding settings: ' + err.message, 'error');
                });
        }

        function saveFeedingConfig() {
            const dur = parseValidDuration();
            if (dur === null) {
                showToast('Please enter a duration between 1 and 30 minutes', 'error');
                document.getElementById('durationInput').focus();
                return;
            }

            fetch('/api/feeding/config', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({ durationMinutes: dur })
            })
            .then(async res => {
                const d = await res.json().catch(() => ({}));
                if (!res.ok) throw new Error(d.error || ('HTTP ' + res.status));
                return d;
            })
            .then(() => {
                savedSnapshot = getSnapshot();
                updateDirtyUI();
                showToast('Feeding duration saved (' + dur + 'm)', 'success');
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

        document.getElementById('durationSlider').addEventListener('input', onSliderInput);
        document.getElementById('durationSlider').addEventListener('change', onSliderInput);
        document.getElementById('durationInput').addEventListener('input', updateDirtyUI);
        document.getElementById('durationInput').addEventListener('change', updateDirtyUI);

        window.addEventListener('beforeunload', (e) => {
            if (hasUnsavedChanges()) {
                e.preventDefault();
                e.returnValue = '';
            }
        });

        document.addEventListener('DOMContentLoaded', loadFeedingConfig);
    </script>
</body>
</html>
)html";

#endif // PAGE_FEEDING_CTRL_H
