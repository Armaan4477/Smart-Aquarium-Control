#ifndef PAGE_OTA_H
#define PAGE_OTA_H

#include <Arduino.h>

const char otaPage[] PROGMEM = R"html(
<!DOCTYPE html>
<html>
<head>
    <script src="/theme.js"></script>
    <link rel="icon" type="image/png" href="/favicon.png">
    <link rel="shortcut icon" type="image/png" href="/favicon.png">
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>OTA Firmware Update</title>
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
            --shadow: 0 2px 10px rgba(0,0,0,0.5);
            --lightbtn-color: #bfa13a;
        }


        [data-theme="dark"] input[type="file"] {
            background-color: #333 !important;
            color: white !important;
            border-color: #555 !important;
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
        .button:active {
            transform: translateY(1px);
        }
        .upload-btn {
            width: 100%;
        }
        .button:hover:not(:disabled) {
            background-color: var(--primary-dark);
            transform: translateY(-2px);
            box-shadow: 0 4px 10px rgba(0,0,0,0.15);
        }
        .button:disabled {
            background-color: var(--text-light);
            cursor: not-allowed;
            transform: none;
            box-shadow: none;
        }

        .container {
            padding: 20px;
            max-width: 600px;
            margin: auto;
        }
        
        .card {
            background: var(--card-color);
            border-radius: var(--border-radius);
            padding: 30px;
            box-shadow: var(--shadow);
            margin-bottom: 20px;
            transition: var(--transition);
        }
        
        .card h2 {
            margin-top: 0;
            color: var(--primary-color);
            border-bottom: 2px solid var(--primary-light);
            padding-bottom: 10px;
            margin-bottom: 20px;
        }
        
        .form-group {
            margin-bottom: 25px;
        }
        
        .form-group label {
            display: block;
            margin-bottom: 8px;
            font-weight: 600;
            color: var(--text-color);
        }
        
        input[type="file"] {
            width: 100%;
            padding: 12px;
            border: 1px solid #ddd;
            border-radius: var(--border-radius);
            font-size: 1rem;
            background-color: #fff;
            transition: var(--transition);
            cursor: pointer;
        }
        
        .progress-container {
            width: 100%;
            background-color: #ddd;
            border-radius: var(--border-radius);
            overflow: hidden;
            margin-bottom: 15px;
            display: none;
            height: 20px;
        }
        
        [data-theme="dark"] .progress-container {
            background-color: #444;
        }
        
        .progress-bar {
            height: 100%;
            background-color: var(--success-color);
            width: 0%;
            transition: width 0.3s ease;
        }
        
        #statusMessage {
            text-align: center;
            font-weight: 600;
            margin-top: 15px;
            padding: 10px;
            border-radius: var(--border-radius);
            display: none;
        }
        
        .status-success {
            background-color: rgba(76, 175, 80, 0.1);
            color: var(--success-color);
            border: 1px solid var(--success-color);
        }
        
        .status-error {
            background-color: rgba(244, 67, 54, 0.1);
            color: var(--error-color);
            border: 1px solid var(--error-color);
        }
        
        .info-note {
            background-color: rgba(33, 150, 243, 0.1);
            color: var(--text-color);
            padding: 12px 15px;
            border-radius: var(--border-radius);
            margin-bottom: 20px;
            font-size: 0.95rem;
            border-left: 4px solid var(--primary-color);
        }
        
        .info-note a {
            color: var(--primary-color);
            font-weight: bold;
            text-decoration: none;
        }
        
        .info-note a:hover {
            text-decoration: underline;
        }
        
        .warning-text {
            color: var(--warning-color);
            font-size: 0.9rem;
            margin-top: 10px;
            display: block;
            text-align: center;
        }
        [data-theme="light"] .warning-text {
            color: #d32f2f;
        }
        @media (max-width: 768px) {
            [data-theme="dark"] {
                --background-color: #000000;
                --card-color: #000000;
            }
            [data-theme="dark"] .temperature-item:not(.error-state),
            [data-theme="dark"] .raw-data-item,
            [data-theme="dark"] .logs-table tr,
            [data-theme="dark"] .logs-table tr:nth-child(even),
            [data-theme="dark"] .logs-table tr:nth-child(odd),
            [data-theme="dark"] .schedule-table tr,
            [data-theme="dark"] .schedule-table tr:nth-child(even),
            [data-theme="dark"] .schedule-table tr:nth-child(odd) {
                background-color: #000000 !important;
            }
            [data-theme="dark"] .temperature-item:not(.error-state):hover,
            [data-theme="dark"] .raw-data-item:hover,
            [data-theme="dark"] .logs-table tr:hover,
            [data-theme="dark"] .schedule-table tr:hover {
                background-color: #111111 !important;
            }
        }
    </style>
</head>
<body>
    <header>
        <h1>Firmware Update</h1>
        <p>Upload a new compiled .bin file via OTA</p>
    </header>
    <div class="container">
        <div class="header-actions">
            <button id="backBtn" onclick="goBack()" class="button">Back to Device Settings</button>
        </div>
        
        <div id="pendingUpdateBanner" style="display: none; background-color: var(--warning-color); color: #000; padding: 15px; border-radius: 8px; margin-bottom: 20px; font-weight: bold;">
            <div style="display: flex; justify-content: space-between; align-items: center; gap: 12px; flex-wrap: wrap;">
                <span id="pendingUpdateText">An update is currently scheduled to be applied at midnight.</span>
                <button type="button" id="cancelSchedBtn" class="button" style="background-color: var(--error-color); padding: 8px 14px; font-size: 0.9rem; margin: 0;" onclick="cancelScheduledOta()">Cancel Scheduled Update</button>
            </div>
        </div>

        <div class="card">
            <h2>Select Firmware</h2>
            
            <div class="info-note">
                <strong>Tip:</strong> It is highly recommended to <a href="/backuprestore">backup your configuration</a> before performing an OTA update.
            </div>

            <form id="uploadForm" enctype="multipart/form-data">
                <div class="form-group">
                    <label for="firmwareFile">Compiled .bin File:</label>
                    <input type="file" id="firmwareFile" name="update" accept=".bin" required>
                </div>
                
                <div class="progress-container" id="progressContainer">
                    <div class="progress-bar" id="progressBar"></div>
                </div>
                
                <div id="statusMessage"></div>
                
                <div style="display: flex; flex-wrap: wrap; gap: 10px; margin-bottom: 15px;">
                    <button type="button" class="button" id="uploadBtnNow" onclick="startUpload('now')" style="flex: 1 1 140px; margin: 0;">Update Now</button>
                    <button type="button" class="button" id="uploadBtnIdle" onclick="startUpload('idle')" style="flex: 1 1 180px; margin: 0; background-color: #009688;">Update When No Schedule Active</button>
                    <button type="button" class="button" id="uploadBtnSchedule" onclick="startUpload('midnight')" style="flex: 1 1 160px; margin: 0; background-color: #2196F3;">Schedule for Midnight</button>
                </div>
                <span class="warning-text">Do not close this page or turn off the device during update!</span>
            </form>
        </div>
        
        <div class="card" id="rollbackCard">
            <h2>Firmware Rollback</h2>
            <p style="margin-bottom: 15px;">If the current firmware is unstable, you can revert to the previously installed version (Dual-Bank OTA).</p>
            <button type="button" class="button" style="background-color: var(--warning-color); color: #000; width: 100%; font-weight: bold;" id="rollbackBtn" onclick="triggerRollback()">Revert to Previous Firmware</button>
        </div>
    </div>

    <script>
        function goBack() {
            window.history.back();
        }

        const form = document.getElementById('uploadForm');
        const fileInput = document.getElementById('firmwareFile');
        const uploadBtn = document.getElementById('uploadBtn');
        const progressContainer = document.getElementById('progressContainer');
        const progressBar = document.getElementById('progressBar');
        const statusMessage = document.getElementById('statusMessage');
        const uploadBtnNow = document.getElementById('uploadBtnNow');
        const uploadBtnIdle = document.getElementById('uploadBtnIdle');
        const uploadBtnSchedule = document.getElementById('uploadBtnSchedule');
        const pendingUpdateBanner = document.getElementById('pendingUpdateBanner');
        const pendingUpdateText = document.getElementById('pendingUpdateText');

        function updatePendingBanner(data) {
            if (data.pendingUpdate) {
                pendingUpdateText.innerText = (data.pendingMode === 'idle')
                    ? 'An update is currently scheduled to be applied when no schedule is active.'
                    : 'An update is currently scheduled to be applied at midnight.';
                pendingUpdateBanner.style.display = 'block';
            } else {
                pendingUpdateBanner.style.display = 'none';
            }
        }

        document.addEventListener('DOMContentLoaded', () => {
            fetch('/api/ota_status')
                .then(res => res.json())
                .then(data => updatePendingBanner(data))
                .catch(err => console.error('Failed to fetch OTA status:', err));
        });

        function startUpload(mode) {
            const file = fileInput.files[0];
            if (!file) {
                showStatus('Please select a file first.', 'error');
                return;
            }
            
            if (!file.name.endsWith('.bin')) {
                showStatus('Invalid file type. Please select a .bin file.', 'error');
                return;
            }

            uploadBtnNow.disabled = true;
            uploadBtnIdle.disabled = true;
            uploadBtnSchedule.disabled = true;
            document.getElementById('backBtn').disabled = true;
            document.getElementById('rollbackBtn').disabled = true;

            const activeBtn = (mode === 'midnight') ? uploadBtnSchedule : (mode === 'idle') ? uploadBtnIdle : uploadBtnNow;
            activeBtn.style.backgroundColor = 'var(--text-light)';
            activeBtn.innerText = 'Uploading...';

            progressContainer.style.display = 'block';
            statusMessage.style.display = 'none';
            progressBar.style.width = '0%';

            const formData = new FormData();
            formData.append('update', file, file.name);

            const xhr = new XMLHttpRequest();
            
            xhr.upload.addEventListener('progress', function(e) {
                if (e.lengthComputable) {
                    const percentComplete = Math.round((e.loaded / e.total) * 100);
                    progressBar.style.width = percentComplete + '%';
                    if (percentComplete === 100) {
                        activeBtn.innerText = 'Flashing...';
                    }
                }
            });

            xhr.addEventListener('load', function() {
                const resp = xhr.responseText.trim();
                if (xhr.status === 200 && (resp === 'OK' || resp === 'OK_REBOOT')) {
                    progressBar.style.backgroundColor = 'var(--success-color)';
                    if (mode === 'midnight') {
                        showStatus('Update successfully scheduled for midnight!', 'success');
                        updatePendingBanner({ pendingUpdate: true, pendingMode: 'midnight' });
                        resetForm();
                    } else if (mode === 'idle' && resp === 'OK') {
                        showStatus('Update scheduled! It will be applied automatically once no schedule is active.', 'success');
                        updatePendingBanner({ pendingUpdate: true, pendingMode: 'idle' });
                        resetForm();
                    } else {
                        const msg = (mode === 'idle')
                            ? 'No schedule is active — applying update now! The device is rebooting. You will be redirected shortly.'
                            : 'Update Successful! The device is rebooting. You will be redirected shortly.';
                        showStatus(msg, 'success');
                        setTimeout(() => {
                            window.location.href = '/';
                        }, 10000);
                    }
                } else {
                    showStatus('Update Failed: ' + (xhr.responseText || 'Unknown error'), 'error');
                    resetForm();
                }
            });

            xhr.addEventListener('error', function() {
                showStatus('Network error occurred during upload.', 'error');
                resetForm();
            });

            xhr.open('POST', '/update?schedule=' + encodeURIComponent(mode), true);
            xhr.send(formData);
        }
        
        function showStatus(msg, type) {
            statusMessage.innerText = msg;
            statusMessage.className = 'status-' + type;
            statusMessage.style.display = 'block';
        }
        
        function resetForm() {
            uploadBtnNow.disabled = false;
            uploadBtnIdle.disabled = false;
            uploadBtnSchedule.disabled = false;
            uploadBtnNow.style.backgroundColor = '';
            uploadBtnIdle.style.backgroundColor = '#009688';
            uploadBtnSchedule.style.backgroundColor = '#2196F3';
            document.getElementById('backBtn').disabled = false;
            document.getElementById('rollbackBtn').disabled = false;
            uploadBtnNow.innerText = 'Update Now';
            uploadBtnIdle.innerText = 'Update When No Schedule Active';
            uploadBtnSchedule.innerText = 'Schedule for Midnight';
            progressBar.style.backgroundColor = 'var(--error-color)';
        }

        async function cancelScheduledOta() {
            if (!confirm('Cancel the scheduled firmware update? The ESP32 will stay on the current firmware without rebooting.')) return;
            const btn = document.getElementById('cancelSchedBtn');
            btn.disabled = true;
            btn.innerText = 'Cancelling...';
            try {
                const res = await fetch('/api/ota_cancel', { method: 'POST' });
                if (!res.ok) {
                    const data = await res.json().catch(() => ({}));
                    throw new Error(data.error || ('HTTP ' + res.status));
                }
                document.getElementById('pendingUpdateBanner').style.display = 'none';
                showStatus('Scheduled firmware update cancelled.', 'success');
            } catch (err) {
                showStatus('Failed to cancel scheduled update: ' + err.message, 'error');
            } finally {
                btn.disabled = false;
                btn.innerText = 'Cancel Scheduled Update';
            }
        }

        function triggerRollback() {
            if (!confirm('Are you sure you want to revert to the previous firmware version? The device will reboot immediately if successful.')) return;
            
            const btn = document.getElementById('rollbackBtn');
            btn.disabled = true;
            document.getElementById('backBtn').disabled = true;
            btn.innerText = 'Rolling back...';
            statusMessage.style.display = 'none';

            fetch('/api/rollback', { method: 'POST' })
            .then(response => {
                if (response.ok) {
                    showStatus('Rollback Successful! Rebooting...', 'success');
                    setTimeout(() => window.location.href = '/', 5000);
                } else {
                    response.text().then(text => {
                        showStatus('Rollback Failed: ' + text, 'error');
                        btn.disabled = false;
                        document.getElementById('backBtn').disabled = false;
                        btn.innerText = 'Revert to Previous Firmware';
                    });
                }
            })
            .catch(error => {
                showStatus('Network error during rollback', 'error');
                btn.disabled = false;
                document.getElementById('backBtn').disabled = false;
                btn.innerText = 'Revert to Previous Firmware';
            });
        }
    </script>
</body>
</html>
)html";

#endif
