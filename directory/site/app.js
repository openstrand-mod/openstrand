'use strict';
async function refresh() {
  const status = document.getElementById('status');
  const button = document.getElementById('refresh');
  button.disabled = true;
  try {
    const reply = await fetch('/v1/servers', {cache: 'no-store', signal: AbortSignal.timeout(10000)});
    if (!reply.ok) throw new Error('Directory unavailable');
    const value = await reply.json();
    if (value.format !== 1 || !Array.isArray(value.servers)) throw new Error('Unknown directory format');
    const rows = document.createDocumentFragment();
    for (const server of value.servers) {
      if (server.expires_at <= value.time) continue;
      const row = document.createElement('tr');
      for (const text of [server.name, server.region, server.preset, server.version,
        `${server.players} / ${server.capacity}`,
        `http://${server.address}:${server.port}${server.prefix ? '/' + server.prefix : ''}`]) {
        const cell = document.createElement('td');
        cell.textContent = text;
        row.append(cell);
      }
      rows.append(row);
    }
    const count = rows.childElementCount;
    document.getElementById('servers').replaceChildren(rows);
    status.textContent = `${count} servers. Updated ${new Date(value.time * 1000).toLocaleTimeString()}.`;
  } catch (error) {
    document.getElementById('servers').replaceChildren();
    status.textContent = 'The directory could not be read. Try refreshing.';
  } finally {
    button.disabled = false;
  }
}
document.getElementById('refresh').addEventListener('click', refresh);
refresh();
setInterval(refresh, 60000);
