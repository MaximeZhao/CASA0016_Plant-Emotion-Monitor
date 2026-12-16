#pragma once

const char PLANT_WEB_PAGE[] PROGMEM = R"PAGE(
<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>PlantWeek</title>
<style>
  :root { font: 16px/1.45 system-ui, sans-serif; color: #202723; background: #fff; }
  * { box-sizing: border-box; }
  body { margin: 0; }
  main { width: min(600px, calc(100% - 48px)); margin: 26px auto 64px; }
  h1 { font-size: 1.55rem; color: #193225; margin: 0 0 22px; }
  h2 { font-size: 1.25rem; margin: 0; }
  p { margin: 0; }
  section { border-top: 1px solid #dce3dd; padding: 22px 0 24px; }
  .heading { display: flex; gap: 12px; align-items: baseline; justify-content: space-between; }
  .heading output, a, summary { color: #1e673f; font-weight: 600; }
  .meter { display: grid; grid-template-columns: repeat(3, minmax(0, 1fr)); gap: 8px; margin: 18px 0 15px; }
  .meter span { position: relative; text-align: center; padding: 23px 0 0; color: #00602d; font: 600 clamp(.52rem, 2.6vw, .66rem)/1.2 ui-monospace, monospace; }
  .meter span:nth-child(2) { color: #785000; }
  .meter span:nth-child(3) { color: #a3192b; }
  .meter span::before { content: ''; position: absolute; inset: 0 0 auto; height: 12px; border-radius: 3px; background: #48ba69; }
  .meter span:nth-child(2)::before { background: #e9c44d; }
  .meter span:nth-child(3)::before { background: #ff7a80; }
  .meter span::after { content: ''; position: absolute; left: calc(50% - .5px); top: 16px; height: 4px; border-left: 1px solid currentColor; }
  .meter span[data-active] i { position: absolute; top: -4px; left: calc(var(--needle, 50%) - 1.5px); width: 3px; height: 20px; border-radius: 2px; background: #17231d; }
  .note { color: #4f6055; font-size: .87rem; }
  .note:empty { display: none; }
  .readings { display: grid; grid-template-columns: repeat(3, 1fr); gap: 10px; margin: 14px 0 13px; }
  .readings dt, label { font-size: .82rem; color: #4f6055; }
  .readings dd { margin: 4px 0 0; font-weight: 650; }
  input, button, select { font: inherit; color: inherit; background: #fff; border: 1px solid #c7d5ca; border-radius: 6px; padding: 8px 10px; }
  select { width: 100%; margin-top: 14px; }
  details { margin-top: 16px; }
  summary { cursor: pointer; display: flex; align-items: center; justify-content: space-between; list-style: none; }
  summary::-webkit-details-marker { display: none; }
  summary::after { content: '+'; }
  details[open] summary::after { content: '−'; }
  .fields { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; margin: 14px 0; }
  label { display: grid; gap: 4px; }
  label input { min-width: 0; width: 100%; }
  button { cursor: pointer; }
  button:disabled { cursor: default; opacity: .6; }
  #preferences-status:not(:empty), #calibration-status:not(:empty), .readings .note { margin-top: 6px; }
  .calibration-actions { display: flex; flex-wrap: wrap; gap: 6px; margin-top: 8px; }
  a { font-size: .86rem; text-decoration: none; }
  .scroll { overflow: auto; max-height: 320px; margin-top: 16px; }
  table { border-collapse: collapse; width: 100%; font-size: .8rem; text-align: left; }
  thead { background: #eff2ef; color: #45554c; }
  th, td { padding: 8px 7px; border-bottom: 1px solid #e1e7e1; white-space: nowrap; }
  td { font-variant-numeric: tabular-nums; }
  @media (max-width: 360px) {
    main { width: calc(100% - 32px); }
    th, td { padding-inline: 5px; }
  }
</style>
</head>
<body>
<main>
  <h1>PlantWeek</h1>
  <section aria-labelledby="health-title">
    <div class="heading"><h2 id="health-title">Plant health</h2><output id="health">—</output></div>
    <div class="meter" id="meter" aria-hidden="true">
      <span><i></i>GOOD</span><span><i></i>NEED MORE CARE</span><span><i></i>BAD</span>
    </div>
    <p id="device-note" class="note" role="status"></p>
  </section>
  <section aria-labelledby="readings-title">
    <h2 id="readings-title">Live readings</h2>
    <dl class="readings">
      <div><dt>Soil</dt><dd id="soil">—</dd><p id="soil-note" class="note"></p></div>
      <div><dt>Temperature</dt><dd id="temperature">—</dd><p id="temp-note" class="note"></p></div>
      <div><dt>Light</dt><dd id="light">—</dd></div>
    </dl>
    <p id="light-today" class="note">Light today: —</p>
  </section>
  <section aria-labelledby="targets-title">
    <h2 id="targets-title">Plant targets</h2>
    <form id="preferences">
      <select name="preset" aria-label="Plant preset">
        <option value="4">Basil</option>
        <option value="2">Snake plant</option>
        <option value="3">Indoor foliage</option>
      </select>
      <details>
        <summary>Custom targets</summary>
        <div class="fields">
          <label>Min. temperature (°C)<input name="min" type="number" min="0" max="50" step=".1"></label>
          <label>Max. temperature (°C)<input name="max" type="number" min="0" max="50" step=".1"></label>
          <label>Water below (%)<input name="water" type="number" min="1" max="100"></label>
          <label>Minimum light (lx)<input name="lux" type="number" min="1" max="60000"></label>
          <label>Light goal (h/day)<input name="hours" type="number" min="1" max="24"></label>
          <label>Daylight starts (0–23)<input name="start" type="number" min="0" max="23"></label>
          <label>Daylight ends (1–24)<input name="end" type="number" min="1" max="24"></label>
        </div>
        <p id="water-target-source" class="note"></p>
        <button type="submit">Save</button>
        <button type="button" id="reset-targets">Restore defaults</button>
      </details>
      <p id="preferences-status" class="note" role="status"></p>
    </form>
    <details id="soil-calibration">
      <summary>Soil calibration</summary>
      <p class="note">Use the same pot and probe depth. Capture dry soil before watering, then moist soil after it drains.</p>
      <p id="reference-status" class="note"></p>
      <div class="calibration-actions">
        <button type="button" data-reference="dry">Capture dry</button>
        <button type="button" data-reference="moist">Capture moist</button>
        <button type="button" data-reference="reset">Reset calibration</button>
      </div>
      <p id="calibration-status" class="note" role="status"></p>
    </details>
  </section>
  <section aria-labelledby="history-title">
    <div class="heading"><h2 id="history-title">History</h2><a href="/history.csv" download="plantweek-history.csv">Download CSV</a></div>
    <p class="note"><a href="/history.csv?undated=1" download="plantweek-undated.csv">Download undated readings</a></p>
    <div class="scroll"><table>
      <thead><tr><th scope="col">Time</th><th scope="col">Soil</th><th scope="col">Temp. (°C)</th><th scope="col">Light (lx)</th><th scope="col">On target</th></tr></thead>
      <tbody id="history"></tbody>
    </table></div>
  </section>
</main>
<script>
  const byId = id => document.getElementById(id);
  const form = byId('preferences');
  const markers = Array.from(byId('meter').querySelectorAll('span'));
  const fields = [['min','targetMin',1], ['max','targetMax',2], ['water','waterBelow',4],
                  ['lux','targetLux',8], ['hours','targetHours',16],
                  ['start','lightStart',32], ['end','lightEnd',64]];
  let historyKey;
  let settingsKey;
  let saving = false;
  let dirty = false;

  async function request(url, options = {}) {
    const controller = new AbortController();
    const timeout = window.setTimeout(() => controller.abort(), 3500);
    try {
      return await fetch(url, {cache: 'no-store', ...options, signal: controller.signal});
    } finally {
      window.clearTimeout(timeout);
    }
  }
  async function read(url) {
    const response = await request(url);
    if (!response.ok) throw new Error('Device unavailable');
    return response;
  }
  function showHealth(health, score) {
    const index = ['GOOD', 'NEED MORE CARE', 'BAD'].indexOf(health);
    markers.forEach((marker, i) => marker.toggleAttribute('data-active', i === index && score !== null));
    if (index < 0 || score === null) {
      byId('health').textContent = 'Insufficient data';
      return;
    }
    const position = index === 0 ? 50 + (100 - score) * 50 / 30 :
      index === 1 ? (70 - score) * 100 / 30 : (40 - score) * 50 / 40;
    markers[index].style.setProperty('--needle', position + '%');
    byId('health').textContent = score + '/100 · ' + ['Good', 'Need more care', 'Bad'][index];
  }
  function loadTargets(data) {
    const key = JSON.stringify([data.preset, data.overrides, ...fields.map(([, prop]) => data[prop])]);
    if (settingsKey === key) return;
    settingsKey = key;
    form.elements.preset.value = data.preset;
    for (const [name, prop, bit] of fields) {
      const input = form.elements[name];
      input.value = data.overrides & bit ? data[prop] : '';
      input.placeholder = data[prop] ?? '';
    }
    byId('water-target-source').textContent = data.overrides & 4
      ? 'Custom watering threshold: ' + data.waterBelow + '%'
      : 'Preset watering threshold: ' + data.waterBelow + '% after calibration. Adjust for your pot.';
  }
  async function saveTargets(useDefaults = false, returnToOverview = false) {
    if (saving) return;
    const body = useDefaults ? new URLSearchParams({preset: form.elements.preset.value})
                             : new URLSearchParams(new FormData(form));
    const status = byId('preferences-status');
    const controls = form.querySelectorAll('button, input, select');
    saving = true;
    status.textContent = 'Saving…';
    for (const control of controls) control.disabled = true;
    try {
      const response = await request('/api/preferences', { method: 'POST', body });
      if (!response.ok) throw new Error(await response.text());
      settingsKey = undefined;
      dirty = false;
      historyKey = undefined;
      if (returnToOverview) {
        form.querySelector('details').open = false;
      }
      status.textContent = 'Targets saved';
      const data = await read('/api/live').then(result => result.json()).catch(() => null);
      if (data) {
        loadTargets(data);
        showReadings(data);
      }
    } catch (err) {
      status.textContent = err.message;
    } finally {
      saving = false;
      for (const control of controls) control.disabled = false;
    }
  }
  form.addEventListener('input', () => { dirty = true; });
  for (const button of byId('soil-calibration').querySelectorAll('[data-reference]')) {
    button.addEventListener('click', async () => {
      if (button.dataset.reference === 'reset' && !window.confirm('Reset the saved soil references?')) return;
      const buttons = byId('soil-calibration').querySelectorAll('button');
      for (const item of buttons) item.disabled = true;
      const status = byId('calibration-status');
      status.textContent = 'Saving…';
      try {
        const result = await request('/api/soil', { method: 'POST',
          body: new URLSearchParams({ reference: button.dataset.reference }) });
        if (!result.ok) throw new Error(await result.text());
        const data = await (await read('/api/live')).json();
        showReadings(data);
        historyKey = undefined;
        status.textContent = button.dataset.reference === 'reset' ? 'Calibration reset' :
          data.calibrated ? 'Calibration complete' : 'Reference saved';
      } catch (error) {
        status.textContent = error.message;
      } finally {
        for (const item of buttons) item.disabled = false;
      }
    });
  }
  form.addEventListener('submit', event => {
    event.preventDefault();
    return saveTargets(false, true);
  });
  form.elements.preset.addEventListener('change', () => saveTargets(false, true));
  byId('reset-targets').addEventListener('click', () => saveTargets(true));

  function showReadings(data) {
    showHealth(data.health, data.score);
    byId('soil').textContent = data.soil === null ? '—' :
      data.calibrated ? data.soilLabel + ' · ' + data.moisture + '%' : 'Raw ' + data.soil;
    byId('soil-note').textContent = data.soil === null ? 'No reading' :
      data.calibrated ? '' : 'Not calibrated';
    byId('temperature').textContent = data.probe === null ? '—' : data.probe.toFixed(1) + ' °C';
    byId('temp-note').textContent = ['Warm', 'Cool'].includes(data.temperatureLabel) ? data.temperatureLabel : '';
    byId('light').textContent = data.lightLabel === '--' ? '—' : data.lightLabel;
    const minutes = data.lightMinutes;
    const duration = minutes === null ? '' :
      minutes < 60 ? minutes + ' min' : Math.floor(minutes / 60) + ' h' + (minutes % 60 ? ' ' + minutes % 60 + ' min' : '');
    byId('light-today').textContent = !data.clockSet ? 'Syncing the device clock…' :
      minutes === null ? 'Light today: no readings yet' :
      'Light on target today: ~' + duration + ' / ' + data.targetHours + ' h';
    byId('device-note').textContent = !data.storageOk ? 'Storage unavailable.' : data.message;
    byId('reference-status').textContent =
      'Dry: ' + (data.dryRef || '—') + ' · Moist: ' + (data.wetRef || '—');
  }
  function renderHistory(csv, data) {
    const rows = csv.trim().split(/\r?\n/).slice(1).map(line => line.split(','));
    const dated = rows.filter(row => row[0]).reverse();
    const fragment = document.createDocumentFragment();
    for (const [time, , , raw, temp, lux, samples, minutes] of dated) {
      const label = time.slice(0,16).replace('T',' ');
      const lightEvidence = minutes ? minutes + ' min' + (samples === '6' ? '' : ' · ' + samples + '/6')
                                    : samples === '0' ? 'No readings' : '—';
      const moisture = !raw ? '—' : !data.calibrated ? 'Raw ' + raw
        : Math.trunc(Math.max(0, Math.min(100, (raw-data.dryRef)*100/(data.wetRef-data.dryRef)))) + '%';
      const row = document.createElement('tr');
      for (const item of [label, moisture, temp || '—', lux || '—', lightEvidence]) {
        const cell = document.createElement('td');
        cell.textContent = item;
        row.append(cell);
      }
      fragment.append(row);
    }
    if (!dated.length) {
      const row = document.createElement('tr');
      const cell = document.createElement('td');
      cell.colSpan = 5;
      cell.textContent = 'No dated history yet';
      row.append(cell);
      fragment.append(row);
    }
    byId('history').replaceChildren(fragment);
  }
  async function refresh() {
    try {
      const data = await (await read('/api/live')).json();
      showReadings(data);
      if (!saving && !dirty) loadTargets(data);
      if (!data.clockSet) {
        await request('/api/clock', { method: 'POST',
          body: new URLSearchParams({epoch: Math.floor(Date.now() / 1000)}) });
      }
      const key = [data.revision, data.dryRef, data.wetRef, data.calibrated, data.targetLux].join(':');
      if (historyKey !== key) {
        renderHistory(await (await read('/history.csv')).text(), data);
        historyKey = key;
      }
    } catch {
      historyKey = undefined;
      byId('device-note').textContent = 'Touch the foil leaf to wake.';
    } finally {
      window.setTimeout(refresh, 3000);
    }
  }
  refresh();
</script>
</body>
</html>
)PAGE";
