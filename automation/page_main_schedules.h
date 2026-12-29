#ifndef PAGE_MAIN_SCHEDULES_H
#define PAGE_MAIN_SCHEDULES_H

#include <Arduino.h>

const char mainSchedules[] PROGMEM = R"html(
<!DOCTYPE html>
<html>
<head>
    <script src="/theme.js"></script>
    <link rel="icon" type="image/png" href="/favicon.png">
    <link rel="shortcut icon" type="image/png" href="/favicon.png">
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Schedules</title>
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
            --lightbtn-color: #bfa13a;
        }

        [data-theme="dark"] .schedule-table tr {
            background-color: #2C2C2C !important;
            color: var(--text-color) !important;
            border-color: #3a3a3a !important;
        }

        [data-theme="dark"] .schedule-table tr:hover {
            background-color: #3C3C3C !important;
        }

        [data-theme="dark"] .schedule-table tr.disabled {
            background-color: #222 !important;
            opacity: 0.78 !important;
        }

        [data-theme="dark"] input,
        [data-theme="dark"] select,
        [data-theme="dark"] textarea {
            background-color: #333 !important;
            color: white !important;
            border-color: #555 !important;
        }

        * {
            box-sizing: border-box;
            margin: 0;
            padding: 0;
        }

        body {
            margin: 0;
            padding: 0 0 40px 0;
            font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif;
            background-color: var(--background-color);
            color: var(--text-color);
            line-height: 1.6;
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

        header h1 {
            margin: 0;
            font-size: 2rem;
            letter-spacing: 0.5px;
        }

        header p {
            margin: 5px 0 0;
            opacity: 0.85;
            font-size: 0.95rem;
        }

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

        .button:active {
            transform: translateY(1px);
        }

        .header-actions {
            margin-bottom: 20px;
            display: flex;
            justify-content: space-between;
            align-items: center;
            flex-wrap: wrap;
            gap: 10px;
        }

        /* Collapsible Sub-Section Cards */
        .subsection-card {
            background-color: var(--card-color);
            border-radius: var(--border-radius);
            box-shadow: var(--shadow);
            margin-bottom: 18px;
            overflow: hidden;
            transition: var(--transition);
            border: 1px solid var(--border-color);
        }

        .subsection-card:hover {
            box-shadow: 0 5px 15px rgba(0,0,0,0.14);
        }

        .subsection-header {
            display: flex;
            justify-content: space-between;
            align-items: center;
            gap: 14px;
            padding: 18px 24px;
            cursor: pointer;
            user-select: none;
            background-color: var(--card-color);
            transition: background-color 0.2s ease;
        }

        .subsection-header:hover {
            background-color: var(--surface-alt);
        }

        .subsection-title-wrap h3 {
            color: var(--primary-color);
            font-size: 1.25rem;
            margin: 0 0 3px 0;
        }

        .subsection-subtitle {
            font-size: 0.88rem;
            color: var(--text-light);
            margin: 0;
        }

        .toggle-pill {
            display: inline-flex;
            align-items: center;
            gap: 6px;
            padding: 7px 14px;
            border-radius: 999px;
            background: rgba(25, 118, 210, 0.12);
            color: var(--primary-color);
            font-size: 0.86rem;
            font-weight: 600;
            white-space: nowrap;
            flex-shrink: 0;
        }

        .subsection-body {
            display: none;
            padding: 20px 24px 24px 24px;
            border-top: 1px solid var(--border-color);
        }

        .subsection-card.open .subsection-body {
            display: block;
        }

        .subsection-card label {
            display: block;
            margin-bottom: 8px;
            font-weight: 500;
            color: var(--text-color);
        }

        .subsection-card input[type=time],
        .subsection-card input[type=number],
        .subsection-card select {
            width: 100%;
            padding: 12px;
            margin: 4px 0 16px 0;
            border-radius: var(--border-radius);
            border: 1px solid var(--border-color);
            font-size: 1rem;
            background-color: var(--card-color);
            color: var(--text-color);
            transition: var(--transition);
        }

        .subsection-card input:focus,
        .subsection-card select:focus {
            outline: none;
            border-color: var(--primary-color);
            box-shadow: 0 0 0 3px var(--primary-light);
        }

        .subsection-card select {
            appearance: none;
            background-image: url('data:image/svg+xml;utf8,<svg fill="%23333" height="24" viewBox="0 0 24 24" width="24" xmlns="http://www.w3.org/2000/svg"><path d="M7 10l5 5 5-5z"/><path d="M0 0h24v24H0z" fill="none"/></svg>');
            background-repeat: no-repeat;
            background-position: right 10px center;
            padding-right: 40px;
            cursor: pointer;
        }

        .form-btn {
            width: 100%;
            padding: 13px;
            background-color: var(--primary-color);
            color: white;
            border: none;
            border-radius: var(--border-radius);
            font-size: 1.05rem;
            font-weight: 600;
            cursor: pointer;
            transition: var(--transition);
            margin-top: 6px;
            box-shadow: var(--shadow);
        }

        .form-btn:hover {
            background-color: var(--primary-dark);
            transform: translateY(-2px);
            box-shadow: 0 4px 10px rgba(0,0,0,0.15);
        }

        .form-btn:active {
            transform: translateY(1px);
        }

        .form-btn.ready {
            background-color: var(--success-color);
        }

        /* Wavemaker Controls Inside Hidden Menu */
        .switch-container {
            display: flex;
            align-items: center;
            justify-content: space-between;
            gap: 14px;
            padding: 14px 16px;
            background: var(--surface-alt);
            border-radius: var(--border-radius);
            margin-bottom: 18px;
            border: 1px solid var(--border-color);
        }
        .switch {
            position: relative;
            display: inline-block;
            width: 58px;
            height: 32px;
            flex-shrink: 0;
            margin: 0 !important;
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
            gap: 16px;
            margin-bottom: 8px;
        }
        .form-group {
            display: flex;
            flex-direction: column;
        }
        .form-group input[type=time],
        .form-group input[type=number] {
            margin-bottom: 4px;
        }
        .form-group small {
            font-size: 0.82rem;
            color: var(--text-light);
            margin-bottom: 8px;
        }

        .info-note {
            background-color: rgba(33, 150, 243, 0.1);
            color: var(--text-color);
            padding: 12px 15px;
            border-radius: var(--border-radius);
            margin: 10px 0 16px 0;
            font-size: 0.93rem;
            border-left: 4px solid var(--primary-color);
        }
        .info-note.warn {
            background-color: rgba(244, 67, 54, 0.12);
            border-left-color: var(--error-color);
            color: var(--error-color);
        }

        .changed-indicator {
            background-color: #fff3cd !important;
            border-left: 4px solid var(--warning-color) !important;
        }
        [data-theme="dark"] .changed-indicator {
            background-color: rgba(255, 193, 7, 0.14) !important;
            border-left: 4px solid var(--warning-color) !important;
        }
        .changed-indicator .subsection-header {
            background-color: transparent !important;
        }
        .form-btn.changes-pending {
            background-color: var(--warning-color) !important;
            color: #333 !important;
            animation: pulse 2s infinite;
        }
        @keyframes pulse {
            0% { transform: scale(1); }
            50% { transform: scale(1.02); }
            100% { transform: scale(1); }
        }

        /* Unified Schedule List Header & Filter Tabs */
        .list-header {
            display: flex;
            justify-content: space-between;
            align-items: center;
            flex-wrap: wrap;
            gap: 12px;
            margin: 26px 0 12px 0;
        }
        .list-header h3 {
            color: var(--primary-color);
            font-size: 1.35rem;
            margin: 0;
        }
        .filter-pills {
            display: flex;
            flex-wrap: wrap;
            gap: 8px;
        }
        .filter-pill {
            padding: 6px 14px;
            border-radius: 999px;
            border: 1px solid var(--border-color);
            background-color: var(--card-color);
            color: var(--text-color);
            font-size: 0.86rem;
            font-weight: 600;
            cursor: pointer;
            transition: var(--transition);
        }
        .filter-pill:hover {
            border-color: var(--primary-color);
            color: var(--primary-color);
        }
        .filter-pill.active {
            background-color: var(--primary-color);
            border-color: var(--primary-color);
            color: #fff;
        }

        .schedule-table {
            width: 100%;
            border: none;
            margin-top: 10px;
        }

        .schedule-table tbody {
            display: flex;
            flex-direction: column;
            gap: 14px;
        }

        .schedule-table tr:first-child {
            display: none;
        }

        .schedule-table tr {
            display: flex;
            flex-direction: row;
            align-items: center;
            background-color: var(--card-color);
            border: 1px solid var(--border-color);
            border-radius: var(--border-radius);
            box-shadow: var(--shadow);
            padding: 15px 24px;
            transition: var(--transition);
            width: 100%;
            justify-content: space-between;
        }

        .schedule-table tr.disabled {
            opacity: 0.72;
        }

        .schedule-table tr:hover {
            transform: translateY(-2px);
            box-shadow: 0 5px 15px rgba(0,0,0,0.1);
        }

        .schedule-table td {
            display: flex;
            flex-direction: column;
            align-items: flex-start;
            padding: 0 10px;
            border-bottom: none;
            text-align: left;
            font-size: 1rem;
            color: var(--text-color);
            flex: 1;
        }

        .schedule-table td:last-child {
            flex-direction: row;
            align-items: center;
            justify-content: flex-end;
            gap: 10px;
            padding: 0;
            margin: 0;
            min-width: 230px;
            flex: 0 0 auto;
        }

        .schedule-table td:nth-child(4) {
            flex: 2.2;
        }

        .schedule-table td:nth-child(1)::before { content: "Relay"; font-weight: 600; color: var(--text-light); font-size: 0.82rem; margin-bottom: 5px; text-transform: uppercase; letter-spacing: 0.5px; white-space: nowrap; }
        .schedule-table td:nth-child(2)::before { content: "On Time"; font-weight: 600; color: var(--text-light); font-size: 0.82rem; margin-bottom: 5px; text-transform: uppercase; letter-spacing: 0.5px; white-space: nowrap; }
        .schedule-table td:nth-child(3)::before { content: "Off Time"; font-weight: 600; color: var(--text-light); font-size: 0.82rem; margin-bottom: 5px; text-transform: uppercase; letter-spacing: 0.5px; white-space: nowrap; }
        .schedule-table td:nth-child(4)::before { content: "Days"; font-weight: 600; color: var(--text-light); font-size: 0.82rem; margin-bottom: 5px; text-transform: uppercase; letter-spacing: 0.5px; white-space: nowrap; }
        .schedule-table td:nth-child(5)::before { content: "Status"; font-weight: 600; color: var(--text-light); font-size: 0.82rem; margin-bottom: 5px; text-transform: uppercase; letter-spacing: 0.5px; white-space: nowrap; }

        .relay-subtag {
            display: inline-block;
            margin-top: 3px;
            padding: 2px 8px;
            border-radius: 999px;
            font-size: 0.74rem;
            font-weight: 600;
            background: rgba(3, 169, 244, 0.14);
            color: var(--primary-color);
        }

        .wm-adjust-note {
            font-size: 0.88rem;
            color: var(--text-light);
            text-align: right;
            line-height: 1.4;
        }
        .wm-settings-link {
            background: rgba(25, 118, 210, 0.12);
            color: var(--primary-color);
            border: 1px solid rgba(25, 118, 210, 0.35);
            border-radius: 999px;
            padding: 6px 12px;
            font-size: 0.85rem;
            font-weight: 600;
            cursor: pointer;
            transition: var(--transition);
            margin-left: 4px;
        }
        .wm-settings-link:hover {
            background: var(--primary-color);
            color: #fff;
            border-color: var(--primary-color);
        }

        .action-button {
            flex: 1;
            padding: 10px 16px;
            margin: 0;
            border: none;
            border-radius: 20px;
            cursor: pointer;
            font-weight: 500;
            font-size: 0.92rem;
            transition: var(--transition);
            color: white;
            box-shadow: 0 2px 5px rgba(0,0,0,0.1);
            text-align: center;
            max-width: 140px;
        }

        .action-button:hover {
            transform: translateY(-2px);
            box-shadow: 0 4px 8px rgba(0,0,0,0.15);
        }

        .action-button:active {
            transform: translateY(1px);
        }

        .action-button.activate { background-color: var(--success-color); color: white; }
        .action-button.activate:hover { background-color: #388E3C; }

        .action-button.deactivate { background-color: var(--warning-color); color: #333; }
        .action-button.deactivate:hover { background-color: #FFA000; }

        .action-button.delete { background-color: var(--error-color); color: white; }
        .action-button.delete:hover { background-color: #D32F2F; }

        .action-button.edit { background-color: var(--accent-color); color: white; }
        .action-button.edit:hover { background-color: #0288D1; }

        .error {
            color: var(--error-color);
            display: none;
            margin-top: -10px;
            margin-bottom: 12px;
            font-size: 0.9rem;
        }

        .error2 {
            color: var(--error-color);
            display: none;
            margin-top: 2px;
            margin-bottom: 12px;
            font-size: 0.9rem;
        }

        .day-checkboxes {
            display: flex;
            flex-wrap: wrap;
            gap: 10px;
            margin-bottom: 16px;
        }

        .day-checkboxes label {
            display: inline-flex;
            align-items: center;
            position: relative;
            padding-left: 30px;
            cursor: pointer;
            font-size: 1rem;
            user-select: none;
            margin-right: 15px;
            margin-bottom: 5px;
        }

        .day-checkboxes input {
            position: absolute;
            opacity: 0;
            cursor: pointer;
            height: 0;
            width: 0;
        }

        .day-checkboxes .checkmark {
            position: absolute;
            top: 0;
            left: 0;
            height: 20px;
            width: 20px;
            background-color: #eee;
            border-radius: 4px;
            transition: var(--transition);
        }

        [data-theme="dark"] .day-checkboxes .checkmark {
            background-color: #3a3a3a;
        }

        .day-checkboxes label:hover input ~ .checkmark {
            background-color: #ccc;
        }

        .day-checkboxes input:checked ~ .checkmark {
            background-color: var(--primary-color);
        }

        .day-checkboxes .checkmark:after {
            content: "";
            position: absolute;
            display: none;
            left: 7px;
            top: 3px;
            width: 5px;
            height: 10px;
            border: solid white;
            border-width: 0 2px 2px 0;
            transform: rotate(45deg);
        }

        .day-checkboxes input:checked ~ .checkmark:after {
            display: block;
        }

        .empty-state {
            text-align: center;
            padding: 24px;
            background: var(--card-color);
            border: 1px solid var(--border-color);
            border-radius: var(--border-radius);
            color: var(--text-light);
            font-size: 0.96rem;
        }

        @media (max-width: 768px) {
            .container { padding: 10px; }
            .form-grid { grid-template-columns: 1fr; }
            .subsection-header { padding: 15px 16px; }
            .subsection-body { padding: 16px; }
            .day-checkboxes {
                flex-direction: column;
                gap: 5px;
            }
            .day-checkboxes label { margin-right: 0; }
            .schedule-table tr {
                flex-direction: column;
                padding: 15px;
            }
            .schedule-table td {
                flex-direction: row;
                justify-content: space-between;
                align-items: center;
                width: 100%;
                border-bottom: 1px solid var(--border-color);
                padding: 12px 0;
                text-align: right;
                flex: none !important;
            }
            .schedule-table td:last-child {
                border-bottom: none;
                justify-content: center;
                padding-top: 15px;
                margin-top: 5px;
                width: 100%;
                min-width: 0;
            }
            .schedule-table td::before {
                margin-bottom: 0 !important;
            }
            .wm-adjust-note {
                text-align: center;
            }
            [data-theme="dark"] {
                --background-color: #000000;
                --card-color: #000000;
                --surface-alt: #000000;
            }
            [data-theme="dark"] .subsection-card,
            [data-theme="dark"] .subsection-header,
            [data-theme="dark"] .switch-container,
            [data-theme="dark"] .filter-pill,
            [data-theme="dark"] .empty-state,
            [data-theme="dark"] .schedule-table tr,
            [data-theme="dark"] .schedule-table tr:nth-child(even),
            [data-theme="dark"] .schedule-table tr:nth-child(odd) {
                background-color: #000000 !important;
                border-color: #222 !important;
            }
            [data-theme="dark"] .filter-pill.active {
                background-color: var(--primary-color) !important;
                border-color: var(--primary-color) !important;
            }
            [data-theme="dark"] .schedule-table tr:hover {
                background-color: #111111 !important;
            }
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
        #toast.error   { background: var(--error-color); display: block !important; }
    </style>
</head>
<body>
    <header>
        <h1>Schedules</h1>
        <p>Manage daily equipment schedules &amp; Wavemaker intervals</p>
    </header>
    <div class="container">
        <div class="header-actions">
            <button onclick="goBack()" class="button">Back to Dashboard</button>
        </div>

        <!-- Sub-section 1: Light & Air Pump Daily Schedule (Hidden Menu) -->
        <div class="subsection-card" id="dailySectionCard">
            <div class="subsection-header" onclick="toggleSection('daily')">
                <div class="subsection-title-wrap">
                    <h3 id="dailyFormHeading">Light &amp; Air Pump Schedule</h3>
                    <p class="subsection-subtitle" id="dailySummaryText">Add or edit recurring weekly ON/OFF schedules</p>
                </div>
                <span class="toggle-pill" id="dailyTogglePill">+ Add Schedule &#9662;</span>
            </div>
            <div class="subsection-body" id="dailySectionBody">
                <label for="relaySelect">Select Relay:</label>
                <select id="relaySelect">
                    <option value="" disabled selected>Select Relay</option>
                    <option value="2">Light</option>
                    <option value="3">Air Pump</option>
                </select>
                <div id="relayError" class="error">Please select a relay.</div>

                <label for="onTime">Start Time:</label>
                <input type="time" id="onTime" placeholder="On Time">
                <div id="onTimeError" class="error">Please enter a start time.</div>

                <label for="offTime">End Time:</label>
                <input type="time" id="offTime" placeholder="Off Time">
                <div id="offTimeError" class="error">Please enter an end time.</div>

                <label>Select Days:</label>
                <div class="day-checkboxes">
                    <label><input type="checkbox" value="0" class="dayCheckbox"><span class="checkmark"></span> Sun</label>
                    <label><input type="checkbox" value="1" class="dayCheckbox"><span class="checkmark"></span> Mon</label>
                    <label><input type="checkbox" value="2" class="dayCheckbox"><span class="checkmark"></span> Tue</label>
                    <label><input type="checkbox" value="3" class="dayCheckbox"><span class="checkmark"></span> Wed</label>
                    <label><input type="checkbox" value="4" class="dayCheckbox"><span class="checkmark"></span> Thu</label>
                    <label><input type="checkbox" value="5" class="dayCheckbox"><span class="checkmark"></span> Fri</label>
                    <label><input type="checkbox" value="6" class="dayCheckbox"><span class="checkmark"></span> Sat</label>
                </div>
                <div id="dayError" class="error2">Please select at least one day.</div>

                <button id="addScheduleBtn" class="form-btn" onclick="addSchedule()">Add Schedule</button>
                <button id="cancelEditBtn" class="form-btn" style="display:none; background-color:#757575; margin-top:10px;" onclick="cancelEdit()">Cancel Edit</button>
            </div>
        </div>

        <!-- Sub-section 2: Wavemaker Interval Settings (Hidden Menu) -->
        <div class="subsection-card" id="wmCard">
            <div class="subsection-header" onclick="toggleSection('wm')">
                <div class="subsection-title-wrap">
                    <h3>Wavemaker Settings</h3>
                    <p class="subsection-subtitle" id="wmSummaryText">Loading periodic interval settings...</p>
                </div>
                <span class="toggle-pill" id="wmTogglePill">Configure &#9662;</span>
            </div>
            <div class="subsection-body" id="wmSectionBody">
                <div class="switch-container">
                    <div>
                        <strong style="font-size: 1.02rem;">Enable Wavemaker Interval Schedule</strong>
                        <p style="margin: 0; font-size: 0.86rem; color: var(--text-light);">Automatically cycles WaveMaker (Relay 1) inside the allowed daily window</p>
                    </div>
                    <label class="switch">
                        <input type="checkbox" id="wmEnabled">
                        <span class="slider"></span>
                    </label>
                </div>

                <div class="form-grid">
                    <div class="form-group">
                        <label for="wmStartTime">Start Time (Allowed Window Start)</label>
                        <input type="time" id="wmStartTime" value="10:00">
                    </div>
                    <div class="form-group">
                        <label for="wmEndTime">End Time (Allowed Window End)</label>
                        <input type="time" id="wmEndTime" value="22:00">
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
                <button id="saveWmBtn" class="form-btn" onclick="saveWavemakerConfig()">Save Settings</button>
            </div>
        </div>

        <!-- Unified Schedule List -->
        <div class="list-header">
            <h3>Configured Schedules</h3>
            <div class="filter-pills">
                <button type="button" class="filter-pill active" data-filter="all" onclick="setListFilter('all')">All (<span id="countAll">0</span>)</button>
                <button type="button" class="filter-pill" data-filter="equipment" onclick="setListFilter('equipment')">Light &amp; Air Pump (<span id="countEquip">0</span>)</button>
                <button type="button" class="filter-pill" data-filter="wavemaker" onclick="setListFilter('wavemaker')">WaveMaker (<span id="countWm">0</span>)</button>
            </div>
        </div>
        <table class="schedule-table" id="scheduleTable">
            <tr>
                <th>Relay</th>
                <th>On Time</th>
                <th>Off Time</th>
                <th>Days</th>
                <th>Status</th>
                <th>Action</th>
            </tr>
        </table>
        <div id="emptyScheduleMsg" class="empty-state" style="display:none;">No schedules found in this view.</div>
    </div>
    <div id="toast"></div>
    <script>
        function showToast(msg, type) {
            const t = document.getElementById('toast');
            t.textContent = msg;
            t.className = 'show ' + (type || '');
            setTimeout(() => { t.className = ''; }, 3000);
        }

        let editingScheduleId = null;
        let allSchedules = [];
        let wavemakerData = { enabled: false, slots: [] };
        let wmSavedSnapshot = '';
        let currentFilter = 'all';

        function isSectionOpen(name) {
            const card = document.getElementById(name === 'wm' ? 'wmCard' : 'dailySectionCard');
            return card && card.classList.contains('open');
        }

        function setSectionOpen(name, open) {
            const card = document.getElementById(name === 'wm' ? 'wmCard' : 'dailySectionCard');
            const pill = document.getElementById(name === 'wm' ? 'wmTogglePill' : 'dailyTogglePill');
            if (!card || !pill) return;
            card.classList.toggle('open', open);
            if (name === 'wm') {
                pill.innerHTML = open ? 'Hide &#9652;' : 'Configure &#9662;';
            } else {
                const label = editingScheduleId !== null ? 'Edit Schedule' : '+ Add Schedule';
                pill.innerHTML = open ? 'Hide &#9652;' : (label + ' &#9662;');
            }
        }

        function toggleSection(name) {
            setSectionOpen(name, !isSectionOpen(name));
        }

        function openWavemakerSection() {
            setSectionOpen('wm', true);
            const card = document.getElementById('wmCard');
            if (card) card.scrollIntoView({ behavior: 'smooth', block: 'start' });
        }

        function setListFilter(filter) {
            currentFilter = filter;
            document.querySelectorAll('.filter-pill').forEach(p => {
                p.classList.toggle('active', p.getAttribute('data-filter') === filter);
            });
            renderUnifiedScheduleTable();
        }

        function goBack() {
            if (hasWmUnsavedChanges() && !confirm('You have unsaved Wavemaker changes. Are you sure you want to leave?')) {
                return;
            }
            window.history.back();
        }

        function addSchedule() {
            document.getElementById('relayError').style.display = 'none';
            document.getElementById('onTimeError').style.display = 'none';
            document.getElementById('offTimeError').style.display = 'none';

            const relay = document.getElementById('relaySelect').value;
            const onTime = document.getElementById('onTime').value;
            const offTime = document.getElementById('offTime').value;
            const dayCheckboxes = document.querySelectorAll('.dayCheckbox');
            let days = Array(7).fill(false);
            dayCheckboxes.forEach(cb => {
                if (cb.checked) days[parseInt(cb.value, 10)] = true;
            });
            let hasError = false;

            if (relay === '') {
                document.getElementById('relayError').style.display = 'block';
                hasError = true;
            }
            if (!onTime) {
                document.getElementById('onTimeError').style.display = 'block';
                hasError = true;
            }
            if (!offTime) {
                document.getElementById('offTimeError').style.display = 'block';
                hasError = true;
            }
            if (days.every(day => day === false)) {
                document.getElementById('dayError').style.display = 'block';
                hasError = true;
            } else {
                document.getElementById('dayError').style.display = 'none';
            }
            if (hasError) return;

            const url = editingScheduleId !== null ? '/schedule/edit' : '/schedule/add';
            const bodyData = { relay, onTime, offTime, days };
            if (editingScheduleId !== null) bodyData.id = editingScheduleId;

            fetch(url, {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify(bodyData)
            })
            .then(async response => {
                if (!response.ok) {
                    let errMsg = 'Server error';
                    try {
                        const data = await response.json();
                        if (data.error) errMsg = data.error;
                    } catch (e) {}
                    throw new Error(errMsg);
                }
                return response.json();
            })
            .then(() => {
                loadAllSchedules();
                showToast(editingScheduleId !== null ? 'Schedule updated successfully!' : 'Schedule added successfully!', 'success');
                if (editingScheduleId !== null) cancelEdit();
            })
            .catch(error => {
                showToast('Failed to save schedule: ' + error.message, 'error');
            });
        }

        function editSchedulePrompt(index) {
            const schedule = allSchedules[index];
            if (!schedule) return;
            const relayVal = schedule.relay !== undefined ? schedule.relay : schedule.relayNumber;
            if (relayVal == 1) {
                openWavemakerSection();
                showToast('WaveMaker schedules are adjusted in Wavemaker Settings above', 'error');
                return;
            }

            editingScheduleId = index;
            document.getElementById('relaySelect').value = relayVal;
            document.getElementById('onTime').value = String(schedule.onHour).padStart(2, '0') + ':' + String(schedule.onMinute).padStart(2, '0');
            document.getElementById('offTime').value = String(schedule.offHour).padStart(2, '0') + ':' + String(schedule.offMinute).padStart(2, '0');

            const dayCheckboxes = document.querySelectorAll('.dayCheckbox');
            schedule.daysOfWeek.forEach((active, i) => {
                dayCheckboxes[i].checked = active;
            });

            document.getElementById('addScheduleBtn').textContent = 'Save Changes';
            document.getElementById('dailyFormHeading').textContent = 'Edit Light / Air Pump Schedule';
            document.getElementById('cancelEditBtn').style.display = 'block';

            setSectionOpen('daily', true);
            checkFields();
            const card = document.getElementById('dailySectionCard');
            if (card) card.scrollIntoView({ behavior: 'smooth', block: 'start' });
        }

        function cancelEdit() {
            editingScheduleId = null;
            document.getElementById('relaySelect').value = '';
            document.getElementById('onTime').value = '';
            document.getElementById('offTime').value = '';
            document.querySelectorAll('.dayCheckbox').forEach(cb => cb.checked = false);

            document.getElementById('addScheduleBtn').textContent = 'Add Schedule';
            document.getElementById('dailyFormHeading').textContent = 'Light & Air Pump Schedule';
            document.getElementById('cancelEditBtn').style.display = 'none';
            setSectionOpen('daily', isSectionOpen('daily'));
            checkFields();
        }

        function deleteSchedule(id) {
            fetch('/schedule/delete?id=' + id, { method: 'DELETE', headers: { 'Content-Type': 'application/json' } })
                .then(response => response.ok ? response.json() : { status: 'error' })
                .then(data => {
                    if (data.status === 'success') {
                        loadAllSchedules();
                        showToast('Schedule deleted successfully', 'success');
                    } else {
                        throw new Error('Failed to delete schedule');
                    }
                })
                .catch(error => { showToast('Failed to delete schedule: ' + error.message, 'error'); });
        }

        function toggleSchedule(id, enabled) {
            fetch('/schedule/update', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({ id, enabled })
            })
            .then(response => response.ok ? response.json() : response.json().then(data => { throw new Error(data.error); }))
            .then(() => {
                loadAllSchedules();
                showToast(enabled ? 'Schedule activated' : 'Schedule deactivated', 'success');
            })
            .catch(error => { showToast('Failed to update schedule: ' + error.message, 'error'); });
        }

        function renderUnifiedScheduleTable() {
            const table = document.getElementById('scheduleTable');
            const emptyMsg = document.getElementById('emptyScheduleMsg');
            table.innerHTML = `<tr>
                <th>Relay</th>
                <th>On Time</th>
                <th>Off Time</th>
                <th>Days</th>
                <th>Status</th>
                <th>Action</th>
            </tr>`;

            const dayNames = ['Sun', 'Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat'];
            const wmSlots = Array.isArray(wavemakerData.slots) ? wavemakerData.slots : [];

            document.getElementById('countEquip').textContent = allSchedules.length;
            document.getElementById('countWm').textContent = wmSlots.length;
            document.getElementById('countAll').textContent = allSchedules.length + wmSlots.length;

            let renderedCount = 0;

            if (currentFilter === 'all' || currentFilter === 'equipment') {
                allSchedules.forEach((schedule, index) => {
                    const row = table.insertRow();
                    if (!schedule.enabled) row.classList.add('disabled');
                    const relayVal = schedule.relay !== undefined ? schedule.relay : schedule.relayNumber;
                    let relayName = 'Unknown';
                    if (relayVal == 1) relayName = 'WaveMaker (Legacy)';
                    else if (relayVal == 2) relayName = 'Light';
                    else if (relayVal == 3) relayName = 'Air Pump';

                    row.insertCell(0).textContent = relayName;
                    row.insertCell(1).textContent = `${String(schedule.onHour).padStart(2, '0')}:${String(schedule.onMinute).padStart(2, '0')}`;
                    row.insertCell(2).textContent = `${String(schedule.offHour).padStart(2, '0')}:${String(schedule.offMinute).padStart(2, '0')}`;

                    const activeDays = [];
                    (schedule.daysOfWeek || []).forEach((active, i) => {
                        if (active) activeDays.push(dayNames[i]);
                    });
                    row.insertCell(3).textContent = activeDays.join(', ');
                    row.insertCell(4).textContent = schedule.enabled ? 'Active' : 'Inactive';

                    const actionCell = row.insertCell(5);
                    if (relayVal != 1) {
                        const toggleBtn = document.createElement('button');
                        toggleBtn.textContent = schedule.enabled ? 'Deactivate' : 'Activate';
                        toggleBtn.className = 'action-button ' + (schedule.enabled ? 'deactivate' : 'activate');
                        toggleBtn.onclick = () => toggleSchedule(index, !schedule.enabled);

                        const editBtn = document.createElement('button');
                        editBtn.textContent = 'Edit';
                        editBtn.className = 'action-button edit';
                        editBtn.onclick = () => editSchedulePrompt(index);

                        actionCell.appendChild(toggleBtn);
                        actionCell.appendChild(editBtn);
                    }

                    const deleteBtn = document.createElement('button');
                    deleteBtn.textContent = 'Delete';
                    deleteBtn.className = 'action-button delete';
                    deleteBtn.onclick = () => deleteSchedule(index);
                    actionCell.appendChild(deleteBtn);
                    renderedCount++;
                });
            }

            if (currentFilter === 'all' || currentFilter === 'wavemaker') {
                wmSlots.forEach((slotText) => {
                    const parts = String(slotText).split('-');
                    const onStr = parts[0] || '--:--';
                    const offStr = parts[1] || '--:--';
                    const row = table.insertRow();
                    if (!wavemakerData.enabled) row.classList.add('disabled');

                    const c0 = row.insertCell(0);
                    c0.innerHTML = '<span>WaveMaker</span><span class="relay-subtag">Interval</span>';
                    row.insertCell(1).textContent = onStr;
                    row.insertCell(2).textContent = offStr;
                    row.insertCell(3).textContent = 'Every Day';
                    row.insertCell(4).textContent = wavemakerData.enabled ? 'Active' : 'Inactive';

                    const actionCell = row.insertCell(5);
                    const hint = document.createElement('span');
                    hint.className = 'wm-adjust-note';
                    hint.innerHTML = 'Adjust in <button type="button" class="wm-settings-link" onclick="openWavemakerSection()">Wavemaker Settings</button>';
                    actionCell.appendChild(hint);
                    renderedCount++;
                });
            }

            emptyMsg.style.display = renderedCount === 0 ? 'block' : 'none';
        }

        function loadAllSchedules() {
            Promise.all([
                fetch('/schedules').then(r => { if (!r.ok) throw new Error('HTTP ' + r.status); return r.json(); }),
                fetch('/api/wavemaker').then(r => { if (!r.ok) throw new Error('HTTP ' + r.status); return r.json(); })
            ])
            .then(([schedules, wm]) => {
                allSchedules = Array.isArray(schedules) ? schedules : [];
                wavemakerData = wm || { enabled: false, slots: [] };
                applyWavemakerFormValues(wavemakerData);
                renderUnifiedScheduleTable();
            })
            .catch(err => {
                showToast('Failed to load schedules: ' + err.message, 'error');
            });
        }

        /* Wavemaker Configuration Helpers */
        function getWmSnapshot() {
            return JSON.stringify([
                document.getElementById('wmEnabled').checked,
                document.getElementById('wmStartTime').value,
                document.getElementById('wmEndTime').value,
                document.getElementById('activationMinutes').value,
                document.getElementById('intervalMinutes').value
            ]);
        }

        function hasWmUnsavedChanges() {
            return wmSavedSnapshot !== '' && getWmSnapshot() !== wmSavedSnapshot;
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
            const st = document.getElementById('wmStartTime').value;
            const en = document.getElementById('wmEndTime').value;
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
            summary += '). Click Save Settings to update the schedule list below.';
            box.textContent = summary;
        }

        function updateWmDirtyUI() {
            const card = document.getElementById('wmCard');
            const btn = document.getElementById('saveWmBtn');
            const dirty = hasWmUnsavedChanges();
            if (card) card.classList.toggle('changed-indicator', dirty);
            if (btn) {
                btn.classList.toggle('changes-pending', dirty);
                btn.textContent = dirty ? 'Save Changes' : 'Save Settings';
            }
            previewCycleMath();
        }

        function applyWavemakerFormValues(data) {
            const st = String(data.startHour ?? 10).padStart(2, '0') + ':' + String(data.startMinute ?? 0).padStart(2, '0');
            const en = String(data.endHour ?? 22).padStart(2, '0') + ':' + String(data.endMinute ?? 0).padStart(2, '0');
            const act = data.activationMinutes ?? 5;
            const ivl = data.intervalMinutes ?? 60;
            const slots = Array.isArray(data.slots) ? data.slots : [];

            document.getElementById('wmEnabled').checked = !!data.enabled;
            document.getElementById('wmStartTime').value = st;
            document.getElementById('wmEndTime').value = en;
            document.getElementById('activationMinutes').value = act;
            document.getElementById('intervalMinutes').value = ivl;

            const summary = document.getElementById('wmSummaryText');
            if (summary) {
                summary.textContent = `${data.enabled ? 'Enabled' : 'Disabled'} · ${st}–${en} · ${act}m on / ${ivl}m wait (${slots.length} cycle${slots.length === 1 ? '' : 's'})`;
            }

            wmSavedSnapshot = getWmSnapshot();
            updateWmDirtyUI();
        }

        function saveWavemakerConfig() {
            const st = document.getElementById('wmStartTime').value;
            const en = document.getElementById('wmEndTime').value;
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
                loadAllSchedules();
            })
            .catch(err => {
                showToast('Failed to save: ' + err.message, 'error');
            });
        }

        function checkFields() {
            const relay = document.getElementById('relaySelect').value;
            const onTime = document.getElementById('onTime').value;
            const offTime = document.getElementById('offTime').value;
            const addBtn = document.getElementById('addScheduleBtn');
            const dayCheckboxes = document.querySelectorAll('.dayCheckbox');
            const oneDayChecked = Array.from(dayCheckboxes).some(cb => cb.checked);
            if (relay && onTime && offTime && oneDayChecked) {
                addBtn.classList.add('ready');
            } else {
                addBtn.classList.remove('ready');
            }
        }

        document.getElementById('relaySelect').addEventListener('change', checkFields);
        document.getElementById('onTime').addEventListener('input', checkFields);
        document.getElementById('offTime').addEventListener('input', checkFields);
        document.querySelectorAll('.dayCheckbox').forEach(cb => cb.addEventListener('change', checkFields));

        ['wmEnabled', 'wmStartTime', 'wmEndTime', 'activationMinutes', 'intervalMinutes'].forEach(id => {
            const el = document.getElementById(id);
            el.addEventListener('input', updateWmDirtyUI);
            el.addEventListener('change', updateWmDirtyUI);
        });

        window.addEventListener('beforeunload', (e) => {
            if (hasWmUnsavedChanges()) {
                e.preventDefault();
                e.returnValue = '';
            }
        });

        document.addEventListener('DOMContentLoaded', () => {
            loadAllSchedules();
            const params = new URLSearchParams(window.location.search);
            if (params.get('section') === 'wavemaker' || window.location.hash === '#wavemaker') {
                openWavemakerSection();
            }
        });
    </script>
</body>
</html>
)html";

#endif // PAGE_MAIN_SCHEDULES_H
