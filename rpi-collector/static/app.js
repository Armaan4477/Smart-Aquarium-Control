let tempChart = null;
let relayStates = { 1: false, 2: false, 3: false };
let _dayBoundaries = [];
let _showDayLines = false;

Chart.register({
    id: 'dayBoundaryLines',
    afterDraw(chart) {
        if (!_showDayLines || _dayBoundaries.length === 0) return;
        const { ctx, scales: { x, y } } = chart;
        const top = y.top;
        const bottom = y.bottom;
        ctx.save();
        for (const midnight of _dayBoundaries) {
            const xPx = x.getPixelForValue(midnight.getTime());
            if (xPx < x.left || xPx > x.right) continue;
            ctx.setLineDash([4, 6]);
            ctx.strokeStyle = 'rgba(148, 163, 184, 0.35)';
            ctx.lineWidth = 1;
            ctx.beginPath();
            ctx.moveTo(xPx, top);
            ctx.lineTo(xPx, bottom);
            ctx.stroke();

            ctx.setLineDash([]);
            ctx.font = '11px Segoe UI, sans-serif';
            const label = midnight.toLocaleDateString(undefined, { month: 'short', day: 'numeric' });
            const textW = ctx.measureText(label).width;
            const pillW = textW + 12;
            const pillH = 20;
            const pillX = xPx - pillW / 2;
            const pillY = top + 8;
            ctx.fillStyle = 'rgba(14, 30, 58, 0.82)';
            ctx.beginPath();
            ctx.roundRect(pillX, pillY, pillW, pillH, 4);
            ctx.fill();
            ctx.fillStyle = 'rgba(220, 232, 248, 0.95)';
            ctx.textAlign = 'center';
            ctx.textBaseline = 'middle';
            ctx.fillText(label, xPx, pillY + pillH / 2);
        }
        ctx.restore();
    }
});

async function loadDashboard() {
    await Promise.all([loadLiveStatus(), loadHealthSummary(), loadChart()]);
}

async function loadLiveStatus() {
    const dot = document.getElementById('conn-dot');
    const txt = document.getElementById('conn-text');
    try {
        const d = await apiJson('/api/esp32/status');
        dot.className = 'dot online';
        txt.textContent = 'ESP32 Connected';

        const wEl = document.getElementById('val-water');
        const aEl = document.getElementById('val-ambient');
        wEl.textContent = d.internal_enabled ? (Number(d.internal_c).toFixed(1) + ' °C') : 'Disabled';
        wEl.classList.toggle('disabled', !d.internal_enabled);
        aEl.textContent = d.external_enabled ? (Number(d.external_c).toFixed(1) + ' °C') : 'Disabled';
        aEl.classList.toggle('disabled', !d.external_enabled);
        if (window.syncHeaderEspClock) window.syncHeaderEspClock(d.timestamp);
        document.getElementById('val-heap').textContent =
            d.free_heap ? Math.round(d.free_heap / 1024) + ' KB' : '--';

        const tsBadge = document.getElementById('badge-timesync');
        tsBadge.textContent = d.time_synced ? 'Synced' : 'Unsynced';
        tsBadge.className = 'badge ' + (d.time_synced ? 'badge-ok' : 'badge-warn');

        const wBadge = document.getElementById('badge-webui');
        if (d.webui_active) {
            wBadge.textContent = d.webui_manual && d.webui_remaining_sec > 0
                ? 'Active (' + Math.ceil(d.webui_remaining_sec / 60) + 'm)'
                : 'Active';
            wBadge.className = 'badge badge-warn';
        } else {
            wBadge.textContent = 'Stopped (RAM Saved)';
            wBadge.className = 'badge badge-ok';
        }

        const relayLabels = { 1: 'WaveMaker', 2: 'Light', 3: 'Air Pump' };
        [1, 2, 3].forEach(n => {
            const on = !!d['relay' + n];
            const ovr = (n === 1 || n === 3) ? !!d.override1 : !!d.override2;
            relayStates[n] = on;
            const btn = document.getElementById('relay-btn-' + n);
            btn.textContent = relayLabels[n] + (ovr ? ' (OVR)' : '');
            if (ovr) {
                btn.className = 'button override';
            } else {
                btn.className = 'button ' + (on ? 'on' : 'off');
            }
        });

        const errBanner = document.getElementById('error-banner');
        if (d.active_errors && d.active_errors > 0) {
            document.getElementById('error-text').textContent =
                'Active ESP32 Error Code: ' + d.active_errors;
            errBanner.classList.remove('hidden');
        } else {
            errBanner.classList.add('hidden');
        }
    } catch (err) {
        dot.className = 'dot offline';
        txt.textContent = 'ESP32 Offline';
    }
}

let _uptimeBaseSec = null;
let _uptimeSyncedAt = 0;
let _uptimeTimer = null;

function formatUptime(totalSec) {
    if (totalSec === null || totalSec === undefined) return '--';
    const sec = Math.max(0, Math.floor(totalSec));
    const d = Math.floor(sec / 86400);
    const h = Math.floor((sec % 86400) / 3600);
    const m = Math.floor((sec % 3600) / 60);
    const s = sec % 60;
    if (d > 0) return `${d}d ${h}h ${m}m ${s}s`;
    if (h > 0) return `${h}h ${m}m ${s}s`;
    if (m > 0) return `${m}m ${s}s`;
    return `${s}s`;
}

function _tickUptime() {
    if (document.hidden || _uptimeBaseSec === null) return;
    const upEl = document.getElementById('val-uptime');
    if (upEl) {
        const elapsed = Math.floor((Date.now() - _uptimeSyncedAt) / 1000);
        upEl.textContent = formatUptime(_uptimeBaseSec + elapsed);
    }
}

function _startUptimeTick(baseSec) {
    _uptimeBaseSec = baseSec;
    _uptimeSyncedAt = Date.now();
    _tickUptime();
    if (!_uptimeTimer && !document.hidden) {
        _uptimeTimer = setInterval(_tickUptime, 1000);
    }
}

function _stopUptimeTick() {
    if (_uptimeTimer) {
        clearInterval(_uptimeTimer);
        _uptimeTimer = null;
    }
}

document.addEventListener('visibilitychange', () => {
    if (document.hidden) {
        _stopUptimeTick();
    } else if (_uptimeBaseSec !== null) {
        _tickUptime();
        if (!_uptimeTimer) _uptimeTimer = setInterval(_tickUptime, 1000);
    }
});

window.addEventListener('pagehide', _stopUptimeTick);

async function loadHealthSummary() {
    try {
        const h = await apiJson('/health');
        document.getElementById('val-db-rows').textContent =
            (h.db_status_rows || 0) + ' status / ' + (h.db_log_rows || 0) + ' logs';
        const upEl = document.getElementById('val-uptime');
        if (upEl) {
            if (h.uptime_pending) {
                _stopUptimeTick();
                _uptimeBaseSec = null;
                upEl.textContent = 'Pending...';
            } else if (h.is_offline) {
                _stopUptimeTick();
                _uptimeBaseSec = null;
                upEl.textContent = 'Offline';
            } else if (h.uptime_seconds !== undefined) {
                _startUptimeTick(h.uptime_seconds);
            } else {
                const rel = await apiJson('/relays/latest').catch(() => null);
                const sec = rel ? ((rel.uptime_days || 0) * 86400 + (rel.uptime_seconds || 0)) : null;
                if (sec !== null) _startUptimeTick(sec);
                else upEl.textContent = '--';
            }
        }
    } catch (e) {}
}

async function manualRefresh() {
    try {
        await apiJson('/api/force_refresh', { method: 'POST' });
        await loadDashboard();
        showToast('Refreshed from ESP32', 'success');
    } catch (err) {
        showToast('Refresh failed: ' + err.message, 'error');
    }
}

async function toggleRelay(num) {
    try {
        const nextState = relayStates[num] ? 'off' : 'on';
        await apiJson('/api/esp32/relay/' + num + '?state=' + nextState, { method: 'POST' });
        await loadLiveStatus();
        showToast('Relay ' + num + ' updated', 'success');
    } catch (err) {
        showToast('Relay update failed: ' + err.message, 'error');
    }
}

async function changeLight() {
    try {
        await apiJson('/api/esp32/relay/oneclick', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ duration: 0 })
        });
        await loadLiveStatus();
        showToast('Light mode toggled', 'success');
    } catch (err) {
        showToast('Failed: ' + err.message, 'error');
    }
}

async function toggleFeeding() {
    try {
        const btn = document.getElementById('btn-feeding');
        const isStarting = !btn.classList.contains('paused');
        await apiJson('/api/esp32/feeding_mode', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ action: isStarting ? 'start' : 'stop' })
        });
        btn.textContent = isStarting ? 'Feeding Mode Active (Stop)' : 'Feeding Mode (5m)';
        btn.className = 'button ' + (isStarting ? 'paused' : 'special-button');
        await loadLiveStatus();
        showToast(isStarting ? 'Feeding mode started' : 'Feeding mode stopped', 'success');
    } catch (err) {
        showToast('Feeding mode failed: ' + err.message, 'error');
    }
}

async function clearErrors() {
    try {
        await apiJson('/api/esp32/error/clear', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ clearAll: true })
        });
        await loadLiveStatus();
        showToast('Errors cleared', 'success');
    } catch (err) {
        showToast('Failed to clear errors: ' + err.message, 'error');
    }
}

function _downsample(arr, maxPoints) {
    if (arr.length <= maxPoints) return arr;
    const step = Math.ceil(arr.length / maxPoints);
    const result = [];
    for (let i = 0; i < arr.length; i += step) result.push(arr[i]);
    if (result[result.length - 1] !== arr[arr.length - 1]) result.push(arr[arr.length - 1]);
    return result;
}

function _midnightsBetween(start, end) {
    const midnights = [];
    const d = new Date(start);
    d.setHours(24, 0, 0, 0);
    while (d <= end) {
        midnights.push(new Date(d));
        d.setDate(d.getDate() + 1);
    }
    return midnights;
}

function initChartIfNeeded() {
    if (tempChart) return;
    const ctx = document.getElementById('tempChart').getContext('2d');
    tempChart = new Chart(ctx, {
        type: 'line',
        data: {
            datasets: [
                {
                    label: 'Water Temp °C',
                    borderColor: '#38bdf8',
                    backgroundColor: 'rgba(56, 189, 248, 0.12)',
                    borderWidth: 2,
                    pointRadius: 0,
                    pointHoverRadius: 6,
                    fill: true,
                    tension: 0.4,
                    data: []
                },
                {
                    label: 'Ambient Temp °C',
                    borderColor: '#34d399',
                    backgroundColor: 'rgba(52, 211, 153, 0.05)',
                    borderWidth: 2,
                    borderDash: [5, 5],
                    pointRadius: 0,
                    pointHoverRadius: 6,
                    fill: false,
                    tension: 0.4,
                    data: []
                }
            ]
        },
        options: {
            responsive: true,
            maintainAspectRatio: false,
            interaction: { mode: 'index', intersect: false },
            plugins: {
                tooltip: {
                    backgroundColor: 'rgba(15, 23, 42, 0.9)',
                    padding: 12,
                    usePointStyle: true,
                    callbacks: {
                        label(ctx) {
                            let label = ctx.dataset.label ? ctx.dataset.label + ': ' : '';
                            if (ctx.parsed.y !== null) label += ctx.parsed.y.toFixed(2) + '°C';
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
                        displayFormats: { minute: 'HH:mm', hour: 'HH:mm', day: 'MMM D' }
                    },
                    grid: { color: 'rgba(148, 163, 184, 0.12)' },
                    ticks: { maxRotation: 0, autoSkip: true, autoSkipPadding: 20 }
                },
                y: {
                    grid: { color: 'rgba(148, 163, 184, 0.12)' },
                    ticks: {
                        callback(value) {
                            const range = this.max - this.min;
                            const decimals = range < 1 ? 2 : 1;
                            return value.toFixed(decimals) + '°C';
                        }
                    }
                }
            }
        }
    });
}

async function loadChart() {
    initChartIfNeeded();
    const sel = document.getElementById('time-range');
    const minutes = parseInt(sel ? sel.value : '4320', 10);
    const hours = minutes / 60;

    let limit = 2000;
    if (hours > 24) limit = 5000;
    if (hours >= 120) limit = 12000;
    if (hours >= 360) limit = 25000;
    if (hours >= 720) limit = 50000;
    if (minutes === 0) limit = 100000;

    let sinceIso = '';
    let sinceDate = null;
    if (minutes > 0) {
        sinceDate = new Date(Date.now() - minutes * 60 * 1000);
        sinceIso = sinceDate.toISOString();
    }

    try {
        const data = await apiJson(`/temperature?limit=${limit}${sinceIso ? `&since=${sinceIso}` : ''}`);
        data.reverse();

        const rawInternal = [];
        const rawExternal = [];
        data.forEach(row => {
            const t = new Date(row.collected_at);
            if (row.internal_enabled && row.internal_c !== null) rawInternal.push({ x: t, y: row.internal_c });
            if (row.external_enabled && row.external_c !== null) rawExternal.push({ x: t, y: row.external_c });
        });

        const maxPts = hours > 0 && hours <= 12 ? Math.max(rawInternal.length, rawExternal.length) : 300;
        tempChart.data.datasets[0].data = _downsample(rawInternal, maxPts);
        tempChart.data.datasets[1].data = _downsample(rawExternal, maxPts);

        const refArr = rawInternal.length > 0 ? rawInternal : rawExternal;
        _showDayLines = (hours > 24 || minutes === 0) && refArr.length > 0;
        _dayBoundaries = _showDayLines ? _midnightsBetween(sinceDate || refArr[0].x, refArr[refArr.length - 1].x) : [];

        let xUnit = 'hour', xStep = 2;
        if (hours > 0 && hours <= 2) { xUnit = 'minute'; xStep = 15; }
        else if (hours > 0 && hours <= 12) { xUnit = 'hour'; xStep = 1; }
        else if (hours > 0 && hours <= 24) { xUnit = 'hour'; xStep = 2; }
        else if (hours > 0 && hours <= 72) { xUnit = 'hour'; xStep = 6; }
        else if (hours > 0 && hours <= 168) { xUnit = 'hour'; xStep = 12; }
        else { xUnit = 'day'; xStep = 1; }

        tempChart.options.scales.x.time.unit = xUnit;
        tempChart.options.scales.x.time.stepSize = xStep;
        tempChart.update();
    } catch (e) {}
}

document.addEventListener('DOMContentLoaded', loadDashboard);
