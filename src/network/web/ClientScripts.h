#ifndef CLIENT_SCRIPTS_H
#define CLIENT_SCRIPTS_H

#include <Arduino.h>

// GitHub update check and download JavaScript
const char SCRIPT_GITHUB_UPDATE[] PROGMEM = R"rawliteral(
<script>
async function checkForUpdate(event) {
    event.preventDefault();
    const btn = document.getElementById('checkUpdateBtn');
    const status = document.getElementById('updateStatus');

    btn.disabled = true;
    btn.innerText = 'Checking...';
    status.style.display = 'none';

    try {
        const response = await fetch('/check-update', { headers: { 'X-Requested-With': 'SpojBoard' } });
        const data = await response.json();

        if (data.error) {
            throw new Error(data.error);
        }

        if (data.available) {
            // A release may ship one build for this board, or several -- one per
            // panel geometry. With one there is nothing to choose. With several
            // the firmware deliberately does not choose: this build runs at any
            // geometry, so picking is the user's call, and changing panels is
            // done exactly this way. Preselect what the device is configured for.
            const opts = data.options || [];
            let chooser = '';
            if (opts.length > 1) {
                const preferred = opts.findIndex(o => o.display && o.display === data.currentDisplay);
                const selected = preferred >= 0 ? preferred : 0;
                chooser = `
                    <p style='margin-bottom:4px;'><strong>Panel layout:</strong></p>
                    <select id='updateVariant' style='width:100%; padding:8px; margin-bottom:10px;'>
                        ${opts.map((o, i) => `
                            <option value='${i}' ${i === selected ? 'selected' : ''}>
                                ${o.display ? escapeHtml(o.display) : 'any layout'} - ${formatBytes(o.size)}
                            </option>`).join('')}
                    </select>
                    <p style='font-size:0.85em; margin-top:0;'>
                        Preselected to match this device's current setting${data.currentDisplay ? ` (${escapeHtml(data.currentDisplay)})` : ''}.
                        Choose a different layout only if you have changed the panels.
                    </p>
                `;
            }

            window.__updateOptions = opts.length ? opts
                : [{ url: data.assetUrl, size: data.fileSize, name: data.fileName, display: '' }];

            status.innerHTML = `
                <div class='card' style='background: #2ed573; color: #000;'>
                    <h3 style='margin-top:0;'>Update Available!</h3>
                    <p><strong>Version:</strong> ${data.releaseName}</p>
                    ${opts.length > 1 ? '' : `<p><strong>File:</strong> ${data.fileName} (${formatBytes(data.fileSize)})</p>`}
                    <details style='margin: 10px 0;'>
                        <summary style='cursor:pointer; font-weight:bold;'>Release Notes</summary>
                        <div style='margin-top:10px; white-space:pre-wrap; font-size:0.9em;'>${escapeHtml(data.releaseNotes)}</div>
                    </details>
                    ${chooser}
                    <button onclick="downloadSelectedUpdate()"
                            style='background:#ff6b6b; color:#fff;'>
                        Download & Install
                    </button>
                </div>
            `;
        } else {
            status.innerHTML = `
                <div class='status ok'>You're up to date!</div>
            `;
        }
        status.style.display = 'block';
    } catch (error) {
        status.innerHTML = `
            <div class='status error'>Error: ${error.message}</div>
        `;
        status.style.display = 'block';
    } finally {
        btn.disabled = false;
        btn.innerText = 'Check for Updates';
    }
}

// Resolve the chosen option, then hand off. The selected index is read from the
// <select> value, never from rendered text.
function downloadSelectedUpdate() {
    const opts = window.__updateOptions || [];
    const sel = document.getElementById('updateVariant');
    const idx = sel ? parseInt(sel.value, 10) : 0;
    const opt = opts[isNaN(idx) ? 0 : idx];
    if (!opt) {
        alert('No firmware selected.');
        return;
    }
    downloadUpdate(opt.url, opt.size);
}

async function downloadUpdate(url, size) {
    if (!confirm('Download and install firmware? Device will reboot after installation.')) {
        return;
    }

    const status = document.getElementById('updateStatus');
    status.innerHTML = `
        <div class='card'>
            <h3>Downloading Firmware...</h3>
            <p style='color:#888; font-size:0.9em;'>Do not power off or disconnect!</p>
            <div style='background:#333; border-radius:5px; overflow:hidden; height:30px; margin:15px 0;'>
                <div id='downloadProgress' style='background:#00d4ff; height:100%; width:0%; transition:width 0.3s;'></div>
            </div>
            <p id='downloadText' style='text-align:center;'>Starting download...</p>
        </div>
    `;

    try {
        const response = await fetch('/download-update', {
            method: 'POST',
            headers: {'Content-Type': 'application/json'},
            body: JSON.stringify({ assetUrl: url, expectedSize: size })
        });

        const data = await response.json();

        if (data.success) {
            status.innerHTML = `
                <div class='status ok'>
                    Update installed successfully! Device rebooting...
                    <p style='margin-top:20px;'>Please wait 15-20 seconds for device to restart.</p>
                </div>
            `;
            setTimeout(() => {
                status.innerHTML += `
                    <div style='margin-top:20px;'>
                        <button onclick='window.location.reload()' style='padding:12px 24px; font-size:16px; cursor:pointer; background:#2ed573; color:#000; border:none; border-radius:8px;'>Reconnect to Device</button>
                    </div>
                `;
            }, 15000);
        } else {
            status.innerHTML = `
                <div class='status error'>
                    Installation failed: ${data.error}
                </div>
            `;
        }
    } catch (error) {
        status.innerHTML = `
            <div class='status error'>
                Download failed: ${error.message}
            </div>
        `;
    }
}

function formatBytes(bytes) {
    if (bytes < 1024) return bytes + ' B';
    if (bytes < 1048576) return (bytes / 1024).toFixed(1) + ' KB';
    return (bytes / 1048576).toFixed(1) + ' MB';
}

function escapeHtml(text) {
    const div = document.createElement('div');
    div.textContent = text;
    return div.innerHTML;
}
</script>
)rawliteral";

// City switching and ETA mode JavaScript
const char SCRIPT_CITY_SWITCH[] PROGMEM = R"rawliteral(
<script>
// City switching logic for new tab structure
document.addEventListener('DOMContentLoaded', function() {
    const citySelect = document.getElementById('city');
    if (!citySelect) return;

    // Add change listener to city selector
    citySelect.addEventListener('change', function() {
        const selectedCity = this.value;

        // Get section elements from Transit Data tab
        const pragueSection = document.getElementById('pragueSection');
        const berlinSection = document.getElementById('berlinSection');
        const mqttSection = document.getElementById('mqttSection');

        // Hide all sections first
        if (pragueSection) pragueSection.style.display = 'none';
        if (berlinSection) berlinSection.style.display = 'none';
        if (mqttSection) mqttSection.style.display = 'none';

        // Show selected section
        if (selectedCity === 'Prague' && pragueSection) {
            pragueSection.style.display = 'block';
        } else if (selectedCity === 'Berlin' && berlinSection) {
            berlinSection.style.display = 'block';
        } else if (selectedCity === 'MQTT' && mqttSection) {
            mqttSection.style.display = 'block';
        }

    });
});
</script>
)rawliteral";


// Rest mode toggle JavaScript
const char SCRIPT_REST_MODE_TOGGLE[] PROGMEM = R"rawliteral(
<script>
async function toggleRestMode() {
    const btn = document.getElementById('restModeBtn');
    // Read STATE, not presentation. This used to be classList.contains('active'),
    // so the button's behaviour depended on how it happened to be styled -- and
    // during a scheduled rest it was styled inactive while the panel was off, so
    // the press asked for a rest that was already running and did nothing.
    const isCurrentlyActive = btn.dataset.restActive === '1';
    const newState = !isCurrentlyActive;

    btn.disabled = true;

    try {
        const response = await fetch('/rest-mode', {
            method: 'POST',
            headers: {'Content-Type': 'application/json'},
            body: JSON.stringify({ enabled: newState })
        });

        const data = await response.json();

        if (data.success) {
            window.location.reload();
        } else {
            alert('Failed to toggle rest mode: ' + (data.error || 'Unknown error'));
            btn.disabled = false;
        }
    } catch (error) {
        alert('Error: ' + error.message);
        btn.disabled = false;
    }
}
</script>
)rawliteral";

// Demo page JavaScript
const char SCRIPT_DEMO[] PROGMEM = R"rawliteral(
<script>
async function startDemo(event) {
    event.preventDefault();
    const form = document.getElementById('demoForm');
    const formData = new FormData(form);

    // Build JSON payload
    const departures = [];
    for (let i = 1; i <= 3; i++) {
        var dep = {
            line: formData.get('line' + i),
            destination: formData.get('dest' + i),
            eta: parseInt(formData.get('eta' + i)),
            platform: formData.get('platform' + i) || '',
            hasAC: formData.has('ac' + i)
        };
        var eta2 = formData.get('eta2_' + i);
        dep.secondEta = (eta2 !== null && eta2 !== '') ? parseInt(eta2) : -1;
        departures.push(dep);
    }

    try {
        const response = await fetch('/start-demo', {
            method: 'POST',
            headers: {'Content-Type': 'application/json'},
            body: JSON.stringify({ departures: departures })
        });

        const data = await response.json();

        if (data.success) {
            document.getElementById('demoStatus').innerHTML = `
                <div class='status ok'>
                    Demo mode active! Check your LED display.
                    <p style='margin-top:10px; color:#000;'>The display is now showing your sample departure data. API polling and time updates are paused.</p>
                </div>
            `;
            document.getElementById('stopDemoForm').style.display = 'block';
        } else {
            document.getElementById('demoStatus').innerHTML = `
                <div class='status error'>Failed to start demo: ${data.error}</div>
            `;
        }
    } catch (error) {
        document.getElementById('demoStatus').innerHTML = `
            <div class='status error'>Error: ${error.message}</div>
        `;
    }
}
</script>
)rawliteral";

// Infotext test page JavaScript
const char SCRIPT_INFOTEXT[] PROGMEM = R"rawliteral(
<script>
function updateStatus(active, text, manual) {
    var el = document.getElementById('infoTextStatus');
    var clearBtn = document.getElementById('clearBtn');
    el.textContent = '';
    if (active) {
        var div = document.createElement('div');
        div.className = 'status ok';
        var source = manual ? 'Manual' : 'API';
        div.textContent = source + ': ' + text;
        el.appendChild(div);
        clearBtn.style.display = '';
    } else {
        var p = document.createElement('p');
        p.style.cssText = 'color:#999; margin:0;';
        p.textContent = 'No infotext active.';
        el.appendChild(p);
        clearBtn.style.display = 'none';
    }
}
async function refreshStatus() {
    try {
        var response = await fetch('/current-infotext');
        var data = await response.json();
        updateStatus(data.active, data.text, data.manual);
    } catch (error) {
        document.getElementById('infoTextStatus').textContent = 'Error: ' + error.message;
    }
}
async function setInfoText(event) {
    event.preventDefault();
    var text = document.getElementById('infoText').value;
    try {
        var response = await fetch('/set-infotext', {
            method: 'POST',
            headers: {'Content-Type': 'application/json'},
            body: JSON.stringify({ text: text })
        });
        var data = await response.json();
        if (data.success) {
            refreshStatus();
        } else {
            document.getElementById('infoTextStatus').textContent = 'Failed: ' + data.error;
        }
    } catch (error) {
        document.getElementById('infoTextStatus').textContent = 'Error: ' + error.message;
    }
}
async function clearInfoText() {
    try {
        var response = await fetch('/clear-infotext', { method: 'POST' });
        var data = await response.json();
        if (data.success) {
            refreshStatus();
            document.getElementById('infoText').value = '';
        }
    } catch (error) {
        document.getElementById('infoTextStatus').textContent = 'Error: ' + error.message;
    }
}
document.addEventListener('DOMContentLoaded', refreshStatus);
</script>
)rawliteral";

// OTA upload progress JavaScript
const char SCRIPT_OTA_UPLOAD[] PROGMEM = R"rawliteral(
<script>
document.getElementById('uploadForm').onsubmit = function() {
    document.getElementById('uploadBtn').disabled = true;
    document.getElementById('progress').style.display = 'block';
    document.getElementById('progressText').innerText = 'Uploading firmware...';
};
</script>
)rawliteral";

// Tab navigation and switching
const char SCRIPT_TAB_NAVIGATION[] PROGMEM = R"rawliteral(
<script>
document.addEventListener('DOMContentLoaded', function() {
    const tabs = document.querySelectorAll('.tab');
    const tabContents = document.querySelectorAll('.tab-content');
    const formActions = document.querySelector('.form-actions');

    tabs.forEach(tab => {
        tab.addEventListener('click', function() {
            const targetTab = this.getAttribute('data-tab');

            tabs.forEach(t => t.classList.remove('active'));
            tabContents.forEach(content => content.classList.remove('active'));

            this.classList.add('active');
            document.getElementById('tab-' + targetTab).classList.add('active');

            // Hide Save button when System tab is active (it has its own buttons)
            if (formActions) {
                formActions.style.display = (targetTab === 'system') ? 'none' : 'block';
            }
        });
    });
});
</script>
)rawliteral";

// Display tab handlers
const char SCRIPT_DISPLAY_TAB[] PROGMEM = R"rawliteral(
<script>
function addLineColorRow() {
    const tbody = document.getElementById('lineColorsTableBody');
    const emptyState = document.getElementById('emptyState');
    if (emptyState) { emptyState.remove(); }

    const row = tbody.insertRow();
    row.innerHTML = '<td><input type=\"text\" class=\"line-input\" placeholder=\"Line number\"></td><td><select class=\"color-select\"><option value=\"RED\">RED</option><option value=\"GREEN\">GREEN</option><option value=\"BLUE\">BLUE</option><option value=\"YELLOW\">YELLOW</option><option value=\"ORANGE\">ORANGE</option><option value=\"PURPLE\">PURPLE</option><option value=\"CYAN\">CYAN</option><option value=\"WHITE\">WHITE</option></select></td><td class=\"center\"><button type=\"button\" class=\"delete-btn\" onclick=\"deleteLineColorRow(this)\">\u2715</button></td>';
}

function deleteLineColorRow(btn) {
    const row = btn.closest('tr');
    const tbody = document.getElementById('lineColorsTableBody');
    row.remove();

    if (tbody.rows.length === 0) {
        const emptyRow = tbody.insertRow();
        emptyRow.id = 'emptyState';
        const cell = emptyRow.insertCell(0);
        cell.colSpan = 3;
        cell.style.textAlign = 'center';
        cell.style.color = '#666';
        cell.style.padding = '20px';
        cell.textContent = 'No line colors configured. Click "+ Add Line Color" to add one.';
    }
}

function restoreDefaultLineColors() {
    var hidden = document.getElementById('lineColorMapData');
    if (!hidden) return;
    var defaultMap = hidden.getAttribute('data-default') || '';
    var tbody = document.getElementById('lineColorsTableBody');
    if (!tbody) return;
    while (tbody.firstChild) tbody.removeChild(tbody.firstChild);
    if (!defaultMap) return;
    var colors = ['RED','GREEN','BLUE','YELLOW','ORANGE','PURPLE','CYAN','WHITE'];
    defaultMap.split(',').forEach(function(pair) {
        var parts = pair.split('=');
        if (parts.length !== 2) return;
        var line = parts[0].trim();
        var color = parts[1].trim();
        var row = tbody.insertRow();
        var td1 = row.insertCell(); var inp = document.createElement('input');
        inp.type = 'text'; inp.className = 'line-input'; inp.value = line; inp.placeholder = 'Line number'; td1.appendChild(inp);
        var td2 = row.insertCell(); var sel = document.createElement('select'); sel.className = 'color-select';
        colors.forEach(function(c) { var o = document.createElement('option'); o.value = c; o.textContent = c; if (c === color) o.selected = true; sel.appendChild(o); });
        td2.appendChild(sel);
        var td3 = row.insertCell(); td3.className = 'center'; var btn = document.createElement('button');
        btn.type = 'button'; btn.className = 'delete-btn'; btn.textContent = '\u2715'; btn.onclick = function() { deleteLineColorRow(btn); }; td3.appendChild(btn);
    });
}

function serializeLineColors() {
    const tbody = document.getElementById('lineColorsTableBody');
    if (!tbody) return '';

    const rows = tbody.querySelectorAll('tr:not(#emptyState)');
    const pairs = [];

    rows.forEach(row => {
        const lineInput = row.querySelector('.line-input');
        const colorSelect = row.querySelector('.color-select');

        if (lineInput && colorSelect && lineInput.value.trim()) {
            pairs.push(lineInput.value.trim() + '=' + colorSelect.value);
        }
    });

    const result = pairs.join(',');
    const hidden = document.getElementById('lineColorMapData');
    if (hidden) hidden.value = result;
    return result;
}

document.addEventListener('DOMContentLoaded', function() {
    var panelGeomSel = document.getElementById('panelGeom');
    if (panelGeomSel) {
        panelGeomSel.addEventListener('change', function() {
            // The value names an ARRANGEMENT (1=2x32, 2=4x32, 3=2x64), so it is
            // not an arithmetic row count -- both 128x64 options give 7 rows.
            var maxDeps = (this.value === '1') ? 3 : 7;
            var numDeps = document.getElementById('numDepartures');
            if (numDeps) {
                numDeps.max = maxDeps;
                if (parseInt(numDeps.value) > maxDeps) numDeps.value = maxDeps;
            }
        });
    }
});
</script>
)rawliteral";

// Platform symbol configuration JavaScript
const char SCRIPT_PLATFORM_SYMBOLS[] PROGMEM = R"rawliteral(
<script>
function addPlatformSymbolRow() {
    var tbody = document.getElementById('platformSymbolsTableBody');
    var emptyState = document.getElementById('symbolEmptyState');
    if (emptyState) { emptyState.remove(); }

    var row = tbody.insertRow();
    var dirOptions = '<option value="1">1 - \u2191 N</option><option value="2">2 - \u2197 NE</option><option value="3">3 - \u2192 E</option><option value="4">4 - \u2198 SE</option><option value="5">5 - \u2193 S</option><option value="6">6 - \u2199 SW</option><option value="7">7 - \u2190 W</option><option value="8">8 - \u2196 NW</option>';
    var colorOptions = '<option value="RED">RED</option><option value="GREEN">GREEN</option><option value="BLUE">BLUE</option><option value="YELLOW">YELLOW</option><option value="ORANGE">ORANGE</option><option value="PURPLE">PURPLE</option><option value="CYAN" selected>CYAN</option><option value="WHITE">WHITE</option>';
    // Safe: dirOptions and colorOptions are static strings with no user input; innerHTML is used for consistent structure with existing patterns (see addLineColorRow)
    row.innerHTML = '<td><input type="text" class="symbol-match" placeholder="B or ID:U693Z2P"></td><td><select class="symbol-dir">' + dirOptions + '</select></td><td><select class="symbol-color">' + colorOptions + '</select></td><td class="center"><button type="button" class="delete-btn" onclick="deletePlatformSymbolRow(this)">\u2715</button></td>';
}

function deletePlatformSymbolRow(btn) {
    var row = btn.closest('tr');
    var tbody = document.getElementById('platformSymbolsTableBody');
    row.remove();

    if (tbody.rows.length === 0) {
        var emptyRow = tbody.insertRow();
        emptyRow.id = 'symbolEmptyState';
        var cell = emptyRow.insertCell(0);
        cell.colSpan = 4;
        cell.style.textAlign = 'center';
        cell.style.color = '#666';
        cell.style.padding = '20px';
        cell.textContent = 'No platform symbols configured. Click "+ Add Symbol" to add one.';
    }
}

function serializePlatformSymbols() {
    var tbody = document.getElementById('platformSymbolsTableBody');
    if (!tbody) return '';

    var rows = tbody.querySelectorAll('tr:not(#symbolEmptyState)');
    var pairs = [];

    rows.forEach(function(row) {
        var matchInput = row.querySelector('.symbol-match');
        var dirSelect = row.querySelector('.symbol-dir');
        var colorSelect = row.querySelector('.symbol-color');

        if (matchInput && dirSelect && colorSelect && matchInput.value.trim()) {
            // CYAN is the default and is left out, so a map without colors is saved unchanged
            var color = colorSelect.value === 'CYAN' ? '' : ':' + colorSelect.value;
            pairs.push(matchInput.value.trim() + '=' + dirSelect.value + color);
        }
    });

    return pairs.join(',');
}
</script>
)rawliteral";

// Optional tab handlers
const char SCRIPT_OPTIONAL_TAB[] PROGMEM = R"rawliteral(
<script>
document.addEventListener('DOMContentLoaded', function() {
    const weatherCheckbox = document.getElementById('weatherEnabled');
    const weatherSettings = document.getElementById('weatherSettings');
    const weatherRefresh = document.getElementById('weatherRefresh');

    if (weatherCheckbox && weatherSettings && weatherRefresh) {
        weatherCheckbox.addEventListener('change', function() {
            const isEnabled = this.checked;
            weatherSettings.style.display = isEnabled ? 'grid' : 'none';
            weatherRefresh.style.display = isEnabled ? 'block' : 'none';
        });
    }
});
</script>
)rawliteral";

// System actions
const char SCRIPT_SYSTEM_ACTIONS[] PROGMEM = R"rawliteral(
<script>
function refreshDepartures() {
    fetch('/refresh', { method: 'POST' })
        .then(() => { alert('Refresh triggered. Departure data will update momentarily.'); })
        .catch(error => { alert('Error: ' + error.message); });
}

function rebootDevice() {
    if (confirm('Reboot the device? This will take about 10 seconds.')) {
        fetch('/reboot', { method: 'POST' })
            .then(() => {
                alert('Rebooting... This page will reload in 15 seconds.');
                setTimeout(() => window.location.reload(), 15000);
            })
            .catch(error => { alert('Error: ' + error.message); });
    }
}

// Config backup (TA-0307). The export is a plain GET: the server sets
// Content-Disposition, so the browser saves it without any script help.
function exportConfig() {
    window.location.href = '/config-export';
}

// The file is read in the BROWSER and POSTed as a raw JSON body, deliberately
// not as a multipart form. urlencoding a 4KB config would roughly double it on
// the wire and make the device build three large heap buffers to decode it;
// a raw body arrives once and is read straight from arg("plain").
function importConfig() {
    var f = document.getElementById('cfgFile');
    var s = document.getElementById('cfgImportStatus');
    if (!f || !f.files || f.files.length === 0) {
        s.style.color = '#fcd34d';
        s.textContent = 'Choose a backup file first.';
        return;
    }
    var geom = document.getElementById('cfgGeom').checked ? '1' : '0';
    var wiring = document.getElementById('cfgWiring').checked ? '1' : '0';
    var btn = document.getElementById('cfgImportBtn');
    var reader = new FileReader();
    reader.onerror = function() {
        s.style.color = '#fb7185';
        s.textContent = 'Could not read that file.';
    };
    reader.onload = function() {
        s.style.color = '#999';
        s.textContent = 'Validating...';
        if (btn) btn.disabled = true;
        fetch('/config-import?geometry=' + geom + '&wiring=' + wiring, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: reader.result
        })
        .then(function(r) { return r.json().then(function(j) { return { ok: r.ok, j: j }; }); })
        .then(function(res) {
            if (btn) btn.disabled = false;
            if (!res.ok || !res.j.ok) {
                s.style.color = '#fb7185';
                s.textContent = (res.j.error || 'Import failed') + ' Nothing was changed.';
                return;
            }
            var msg = 'Restored ' + res.j.fields + ' settings.';
            if (res.j.boardMismatch) {
                msg += ' File came from ' + res.j.fileBoard + '.';
            }
            if (res.j.wiringRefused) {
                msg += ' Panel wiring was NOT restored \u2014 it belongs to a different board.';
            }
            if (res.j.geometryApplied) { msg += ' Panel arrangement restored.'; }
            if (res.j.wiringApplied) { msg += ' Panel wiring restored.'; }
            s.style.color = '#4ade80';
            s.textContent = msg + ' Rebooting...';
            setTimeout(function() { window.location.href = '/'; }, 15000);
        })
        .catch(function(e) {
            if (btn) btn.disabled = false;
            s.style.color = '#fb7185';
            s.textContent = 'Error: ' + e.message;
        });
    };
    reader.readAsText(f.files[0]);
}

// The device password saves on its own: this tab is outside configForm.
function saveDevicePassword(event) {
    event.preventDefault();
    var form = event.target;
    var btn = document.getElementById('webPasswordBtn');
    var s = document.getElementById('webPasswordStatus');
    var data = new FormData(form);
    if (!data.get('web_password') && !data.get('web_password_confirm') && !data.has('web_password_remove')) {
        s.style.color = '#fcd34d';
        s.textContent = 'Type a password first.';
        return;
    }
    btn.disabled = true;
    s.style.color = '#999';
    s.textContent = 'Saving...';
    fetch('/save', { method: 'POST', body: data })
        .then(function(r) {
            return r.text().then(function(text) {
                if (!r.ok) { throw new Error(text || 'HTTP ' + r.status); }
                return { json: (r.headers.get('content-type') || '').includes('application/json'), text: text };
            });
        })
        .then(function(res) {
            if (!res.json) {
                // Setup mode restarts and answers with the restart page.
                document.open();
                document.write(res.text);
                document.close();
                return;
            }
            s.style.color = '#4ade80';
            s.textContent = 'Saved!';
            // Show the new state of this section.
            setTimeout(function() { window.location.reload(); }, 1000);
        })
        .catch(function(e) {
            btn.disabled = false;
            s.style.color = '#fb7185';
            s.textContent = e.message;
        });
}

// Type-to-confirm. The button is driven from the field's VALUE, and the same
// word is required by the server -- the disabled attribute here is a courtesy,
// not the guard.
function onResetConfirmInput() {
    var v = document.getElementById('resetConfirm');
    var b = document.getElementById('resetBtn');
    if (!v || !b) { return; }
    var ok = (v.value === 'RESET');
    b.disabled = !ok;
    b.style.opacity = ok ? '1' : '0.5';
}

function factoryReset() {
    var v = document.getElementById('resetConfirm');
    if (!v || v.value !== 'RESET') { return; }
    var b = document.getElementById('resetBtn');
    if (b) { b.disabled = true; b.textContent = 'Erasing...'; }
    var kw = document.getElementById('keepWifi');
    var kd = document.getElementById('keepDisplay');
    var body = 'confirm=RESET'
             + '&keep_wifi=' + ((kw && kw.checked) ? '1' : '0')
             + '&keep_display=' + ((kd && kd.checked) ? '1' : '0');
    var staysOnNetwork = !!(kw && kw.checked);
    fetch('/clear-config', {
        method: 'POST',
        headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
        body: body
    })
        .then(function(r) {
            if (!r.ok) { throw new Error('refused (HTTP ' + r.status + ')'); }
            // Keeping WiFi means the device comes back on THIS address, so the
            // reload actually lands somewhere. Without it the page is about to
            // become unreachable and saying "reloading" would be a lie.
            if (b) {
                b.textContent = staysOnNetwork
                    ? 'Erased \u2014 rebooting, back shortly'
                    : 'Erased \u2014 rebooting into setup mode';
            }
            setTimeout(function() { window.location.href = '/'; }, 20000);
        })
        .catch(function(error) {
            if (b) { b.disabled = false; b.textContent = 'Erase Everything'; }
            alert('Error: ' + error.message);
        });
}
</script>
)rawliteral";

// Configuration form save with per-tab field collection
const char SCRIPT_HARDWARE[] PROGMEM = R"rawliteral(
<script>
function hwTestPattern() {
    var s = document.getElementById('hwActionStatus');
    if (s) s.textContent = 'Drawing test pattern...';
    fetch('/hw-test', { method: 'POST' })
        .then(function(r) { return r.json(); })
        .then(function(j) {
            if (s) s.textContent = j.ok
                ? 'Test pattern on the panel. Each letter must sit on its own colour.'
                : 'Test pattern unavailable.';
        })
        .catch(function() { if (s) s.textContent = 'Request failed.'; });
}

function hwResetPins() {
    var s = document.getElementById('hwActionStatus');
    if (s) s.textContent = 'Restoring built-in wiring and rebooting...';
    fetch('/reset-display-pins', { method: 'POST' })
        .then(function() {
            if (s) s.textContent = 'Rebooting with the built-in wiring. Reload in ~20s.';
        })
        .catch(function() {
            // The device reboots mid-request, so a network error here is the
            // expected outcome rather than a failure.
            if (s) s.textContent = 'Rebooting with the built-in wiring. Reload in ~20s.';
        });
}
</script>
)rawliteral";

const char SCRIPT_CONFIG_SAVE[] PROGMEM = R"rawliteral(
<script>
document.addEventListener('DOMContentLoaded', function() {
    var form = document.getElementById('configForm');
    if (!form) return;

    form.addEventListener('submit', async function(e) {
        e.preventDefault();

        var submitBtn = form.querySelector('button[type="submit"]');
        var originalText = submitBtn.innerText;
        var originalBackground = submitBtn.style.background;

        submitBtn.disabled = true;
        submitBtn.innerText = '💾 Saving...';

        try {
            // Determine active tab
            var activeTabBtn = document.querySelector('.tab.active');
            var activeTabName = activeTabBtn ? activeTabBtn.getAttribute('data-tab') : null;

            // AP mode: button text includes "Connect to WiFi"
            var isApMode = originalText.includes('Connect to WiFi');

            // Run serialization before collecting form data
            if ((activeTabName === 'display' || isApMode) && typeof serializeLineColors === 'function') {
                // The device stores 255 bytes (Config::lineColorMap)
                if (new TextEncoder().encode(serializeLineColors()).length > 255) {
                    throw new Error('Too many line colors to save. Remove a row.');
                }
            }
            if ((activeTabName === 'display' || isApMode) && typeof serializePlatformSymbols === 'function') {
                var symData = serializePlatformSymbols();
                // The device stores 255 bytes (Config::platformSymbolMap) and cuts the rest without an error
                if (new TextEncoder().encode(symData).length > 255) {
                    throw new Error('Too many platform symbols to save. Remove a row or shorten a match.');
                }
                var symInput = document.getElementById('platformSymbolMapData');
                if (symInput) symInput.value = symData;
            }

            // Validate rest mode periods (HH:MM-HH:MM format)
            if (activeTabName === 'optional' || isApMode) {
                var restInput = document.getElementById('restModePeriods');
                if (restInput && restInput.value.trim()) {
                    var periods = restInput.value.split(',');
                    for (var i = 0; i < periods.length; i++) {
                        var p = periods[i].trim();
                        if (!/^\d{2}:\d{2}-\d{2}:\d{2}$/.test(p)) {
                            throw new Error('Invalid rest period: "' + p + '". Use HH:MM-HH:MM format.');
                        }
                        var parts = p.split(/[-:]/);
                        var h1 = parseInt(parts[0]), m1 = parseInt(parts[1]);
                        var h2 = parseInt(parts[2]), m2 = parseInt(parts[3]);
                        if (h1 > 23 || m1 > 59 || h2 > 23 || m2 > 59) {
                            throw new Error('Invalid time in "' + p + '". Hours: 00-23, minutes: 00-59.');
                        }
                    }
                }
            }

            var formData;
            if (isApMode || !activeTabName || activeTabName === 'system') {
                // AP mode or fallback: send ALL fields
                formData = new FormData(form);
            } else {
                // STA mode: only collect inputs from the active tab panel
                formData = new FormData();
                formData.append('tab', activeTabName);
                var panel = document.getElementById('tab-' + activeTabName);
                if (panel) {
                    panel.querySelectorAll('input, select, textarea').forEach(function(el) {
                        if (!el.name) return;
                        if (el.type === 'checkbox') {
                            if (el.checked) formData.append(el.name, el.value || 'on');
                        } else if (el.type === 'radio') {
                            if (el.checked) formData.append(el.name, el.value);
                        } else {
                            formData.append(el.name, el.value);
                        }
                    });
                }
            }

            var response = await fetch('/save', {
                method: 'POST',
                body: formData
            });

            if (!response.ok) {
                var errorText = await response.text();
                throw new Error(errorText || 'HTTP ' + response.status);
            }

            var contentType = response.headers.get('content-type');

            if (contentType && contentType.includes('application/json')) {
                var data = await response.json();

                if (data.success) {
                    submitBtn.style.background = '#2ed573';
                    submitBtn.innerText = '✓ Saved!';

                    setTimeout(function() {
                        submitBtn.style.background = originalBackground;
                        submitBtn.innerText = originalText;
                        submitBtn.disabled = false;
                    }, 2000);
                } else {
                    throw new Error(data.message || 'Save failed');
                }
            } else {
                // Restart required - replace page with restart confirmation
                // Safe: HTML comes from our own trusted ESP32 server
                var restartHtml = await response.text();
                document.open();
                document.write(restartHtml);
                document.close();
            }
        } catch (error) {
            submitBtn.style.background = '#ff6b6b';
            submitBtn.innerText = '✗ Save Failed';

            var errorDiv = document.getElementById('save-error-msg');
            if (!errorDiv) {
                errorDiv = document.createElement('div');
                errorDiv.id = 'save-error-msg';
                errorDiv.style.cssText = 'margin-top:10px; padding:12px; background:#ff6b6b; color:#fff; border-radius:8px; font-size:14px;';
                submitBtn.parentElement.appendChild(errorDiv);
            }
            errorDiv.textContent = error.message;
            errorDiv.style.display = 'block';

            setTimeout(function() {
                submitBtn.style.background = originalBackground;
                submitBtn.innerText = originalText;
                submitBtn.disabled = false;
                if (errorDiv) errorDiv.style.display = 'none';
            }, 5000);
        }
    });
});
</script>
)rawliteral";

#endif // CLIENT_SCRIPTS_H
