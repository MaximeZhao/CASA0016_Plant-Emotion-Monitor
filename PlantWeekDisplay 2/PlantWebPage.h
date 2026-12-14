#pragma once

const char PLANT_WEB_PAGE[] PROGMEM = R"PAGE(
<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>PlantWeek</title>
<style>
  :root { color-scheme: light; font: 16px system-ui, sans-serif; color: #27362e; background: #fff; }
  * { box-sizing: border-box; }
  body { margin: 0; }
  main { width: min(660px, calc(100% - 32px)); margin: 28px auto 42px; }
  h1 { font-size: 1.65rem; margin: 0 0 18px; }
  h2 { font-size: 1rem; margin: 0 0 10px; }
  p { margin: 0; }
  .gauge { width: min(345px, 100%); margin: 0 auto 20px; }
  .gauge svg { display: block; width: 100%; height: auto; }
  .readings { display: grid; grid-template-columns: repeat(3, 1fr); gap: 12px; margin: 0; }
  .readings dt { font-size: .85rem; color: #4f6255; }
  .readings dd { margin: 4px 0 0; font-weight: 600; font-size: clamp(1rem, 4vw, 1.35rem); }
  section { border-top: 1px solid #dde4de; padding: 18px 0 0; margin-top: 18px; }
  form { display: flex; flex-wrap: wrap; gap: 10px; align-items: end; }
  label { display: grid; gap: 4px; font-size: .85rem; }
  input, button { font: inherit; color: inherit; border: 1px solid #a1b3a7; border-radius: 6px; padding: 6px 9px; background: white; }
  input { width: 86px; }
  button:not(:disabled) { cursor: pointer; }
  a { color: #2a503a; font-size: .88rem; }
  #device-note:not(:empty), #preferences-status:not(:empty) { color: #4f6255; font-size: .88rem; margin-top: 8px; }
  .section-title { display: flex; justify-content: space-between; align-items: baseline; gap: 8px; }
  .scroll { overflow: auto; max-height: 315px; }
  table { width: 100%; border-collapse: collapse; text-align: left; font-size: .84rem; }
  th, td { padding: 8px 6px; border-bottom: 1px solid #e3e8e4; white-space: nowrap; }
  th { position: sticky; top: 0; background: white; }
</style>
<main>
  <h1>PlantWeek</h1>
  <div class="gauge">
    <svg viewBox="0 0 355 289" role="img" aria-labelledby="plant-gauge-title">
      <title id="plant-gauge-title">Plant health gauge</title>
      <image href="/gauge.png" width="355" height="289"/>
      <g id="gauge-needle" visibility="hidden">
        <path d="M173 164 L177.5 41 L182 164 Z" fill="#593f22"/>
        <circle cx="177.5" cy="164" r="7" fill="#593f22"/>
        <circle cx="177.5" cy="164" r="2" fill="#f4d58c"/>
      </g>
    </svg>
  </div>
  <dl class="readings">
    <div><dt>Soil moisture</dt><dd id="moisture">–</dd></div>
    <div><dt>Root temperature</dt><dd id="probe">–</dd></div>
    <div><dt>Light</dt><dd id="lux">–</dd></div>
  </dl>
  <p id="device-note" role="status"></p>
  <section aria-labelledby="settings-title">
    <h2 id="settings-title">Target temperature</h2>
    <form id="preferences">
      <label>Min °C <input name="min" type="number" min="0" max="50" step="0.1" required></label>
      <label>Max °C <input name="max" type="number" min="0" max="50" step="0.1" required></label>
      <button type="submit">Save</button>
      <button type="button" id="clear-target">Clear</button>
    </form>
    <p id="preferences-status" role="status"></p>
  </section>
  <section aria-labelledby="history-title">
    <div class="section-title">
      <h2 id="history-title">Saved readings</h2>
      <a href="/history.csv" download="plantweek-history.csv">Download CSV</a>
    </div>
    <div class="scroll">
      <table>
        <thead><tr><th scope="col">Time</th><th scope="col">Soil raw</th><th scope="col">°C</th><th scope="col">lux</th></tr></thead>
        <tbody id="history"></tbody>
      </table>
    </div>
  </section>
</main>
<script>
  const byId = id => document.getElementById(id);
  const gaugeAngles = { GOOD: -51, 'NEED MORE CARE': 0, BAD: 51 };
  const preferences = byId('preferences');
  let historyRevision = null;
  let preferencesLoaded = false;

  const get = async url => {
    const response = await fetch(url, { cache: 'no-store', signal: AbortSignal.timeout(2500) });
    if (!response.ok) throw new Error('Device unavailable');
    return response;
  };
  function showGauge(health) {
    const angle = gaugeAngles[health];
    const needle = byId('gauge-needle');
    if (angle !== undefined) {
      needle.setAttribute('transform', 'rotate(' + angle + ' 177.5 164)');
      needle.removeAttribute('visibility');
    }
    byId('plant-gauge-title').textContent = 'Plant health gauge · ' + health;
  }
  function recordedLabel(row) {
    const [time, session, uptime] = row;
    if (time) return time.replace('T', ' ').replace(/:[0-9]{2}[+-][0-9]{4}$/, '');
    return 'Run ' + session + ' · ' + Math.floor(Number(uptime) / 60) + ' min';
  }
  function renderHistory(csv) {
    const rows = csv.trim().split(/\r?\n/).slice(1).map(row => row.split(','));
    const dated = rows.filter(row => row[0]).reverse();
    const undated = rows.filter(row => !row[0]).reverse();
    const fragment = document.createDocumentFragment();
    for (const row of dated.concat(undated)) {
      const record = document.createElement('tr');
      for (const value of [recordedLabel(row), ...row.slice(3)]) {
        const cell = document.createElement('td');
        cell.textContent = value || '–';
        record.append(cell);
      }
      fragment.append(record);
    }
    byId('history').replaceChildren(fragment);
  }
  async function savePreferences(body) {
    for (const button of preferences.querySelectorAll('button')) button.disabled = true;
    try {
      const response = await fetch('/api/preferences', { method: 'POST', body, signal: AbortSignal.timeout(2500) });
      if (!response.ok) throw new Error(await response.text());
      if (body.has('clear')) preferences.reset();
      byId('preferences-status').textContent = 'Saved';
    } catch (error) {
      byId('preferences-status').textContent = error.name === 'TimeoutError' ? 'Device unavailable' : error.message;
    } finally {
      for (const button of preferences.querySelectorAll('button')) button.disabled = false;
    }
  }
  preferences.addEventListener('submit', event => {
    event.preventDefault();
    savePreferences(new URLSearchParams(new FormData(preferences)));
  });
  byId('clear-target').addEventListener('click', () =>
    savePreferences(new URLSearchParams({ clear: '1' })));

  async function refresh() {
    try {
      const data = await (await get('/api/live')).json();
      showGauge(data.health);
      byId('moisture').textContent = data.moisture === null ? '–' : data.moisture + '%';
      byId('probe').textContent = data.probe === null ? '–' : data.probe.toFixed(1) + ' °C';
      byId('lux').textContent = data.lux === null ? '–' : data.lux.toFixed(1) + ' lux';
      if (!preferencesLoaded) {
        if (data.targetMin !== null) {
          preferences.elements.min.value = data.targetMin;
          preferences.elements.max.value = data.targetMax;
        }
        preferencesLoaded = true;
      }
      const notes = [];
      if (!data.storageOk) notes.push('Storage unavailable');
      if (!data.clockSet) {
        const result = await fetch('/api/clock', {
          method: 'POST',
          body: new URLSearchParams({ epoch: Math.floor(Date.now() / 1000) }),
          signal: AbortSignal.timeout(2500),
        });
        if (!result.ok) notes.push('Clock not set');
      }
      byId('device-note').textContent = notes.join(' · ');
      if (historyRevision !== data.revision) {
        renderHistory(await (await get('/history.csv')).text());
        historyRevision = data.revision;
      }
    } catch {
      historyRevision = null;
      byId('device-note').textContent = 'Touch the foil leaf to wake.';
    } finally {
      window.setTimeout(refresh, 3000);
    }
  }
  refresh();
</script>
</html>
)PAGE";
