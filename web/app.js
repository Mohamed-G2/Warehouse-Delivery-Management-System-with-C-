(() => {
  "use strict";

  let currentState = null;
  let playTimer = null;
  let isPlaying = false;
  let showMatrix = false;

  // DOM References
  const tsValue = document.getElementById("tsValue");
  const simStatusBadge = document.getElementById("simStatusBadge");
  const sampleSelect = document.getElementById("sampleSelect");
  const btnLoadSample = document.getElementById("btnLoadSample");
  const fileInput = document.getElementById("fileInput");
  const btnStep = document.getElementById("btnStep");
  const btnPlay = document.getElementById("btnPlay");
  const speedSlider = document.getElementById("speedSlider");
  const speedValue = document.getElementById("speedValue");
  const btnRunSilent = document.getElementById("btnRunSilent");
  const btnReset = document.getElementById("btnReset");
  const btnExport = document.getElementById("btnExport");
  const btnToggleMatrix = document.getElementById("btnToggleMatrix");
  const matrixOverlay = document.getElementById("matrixOverlay");
  const toastBanner = document.getElementById("toastBanner");

  // Toast helper
  let toastTimeout = null;
  function showToast(msg, isError = false) {
    toastBanner.textContent = msg;
    toastBanner.classList.toggle("error", isError);
    toastBanner.classList.remove("hidden");
    clearTimeout(toastTimeout);
    toastTimeout = setTimeout(() => toastBanner.classList.add("hidden"), 3200);
  }

  function escapeHtml(str) {
    return String(str)
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;")
      .replace(/"/g, "&quot;");
  }

  // API Wrapper (All simulation runs strictly in C++ backend)
  async function apiRequest(url, options = {}) {
    const res = await fetch(url, options);
    const contentType = res.headers.get("content-type") || "";
    if (!res.ok) {
      let msg = `HTTP ${res.status}`;
      if (contentType.includes("application/json")) {
        const data = await res.json();
        if (data.error) msg = data.error;
      }
      throw new Error(msg);
    }
    return res.json();
  }

  async function loadSamplesList() {
    try {
      const data = await apiRequest("/api/samples");
      sampleSelect.innerHTML = "";
      (data.samples || []).forEach((file) => {
        const opt = document.createElement("option");
        opt.value = file;
        opt.textContent = file;
        sampleSelect.appendChild(opt);
      });
    } catch (err) {
      showToast("Failed to load sample list: " + err.message, true);
    }
  }

  async function fetchState() {
    try {
      const state = await apiRequest("/api/state");
      renderAll(state);
    } catch (err) {
      showToast("Connection error: " + err.message, true);
    }
  }

  async function loadSelectedSample() {
    stopAutoPlay();
    const sample = sampleSelect.value;
    if (!sample) return;
    try {
      const state = await apiRequest(`/api/load?sample=${encodeURIComponent(sample)}`, {
        method: "POST",
      });
      renderAll(state);
      showToast(`Loaded scenario: ${sample}`);
    } catch (err) {
      showToast("Load failed: " + err.message, true);
    }
  }

  async function uploadCustomFile(file) {
    stopAutoPlay();
    try {
      const text = await file.text();
      const state = await apiRequest(`/api/load?filename=${encodeURIComponent(file.name)}`, {
        method: "POST",
        headers: { "Content-Type": "text/plain; charset=utf-8" },
        body: text,
      });
      renderAll(state);
      showToast(`Uploaded & loaded: ${file.name}`);
    } catch (err) {
      showToast("Upload failed: " + err.message, true);
    }
  }

  async function stepSimulation() {
    if (!currentState || !currentState.loaded || currentState.finished) {
      stopAutoPlay();
      return;
    }
    try {
      const state = await apiRequest("/api/step", { method: "POST" });
      renderAll(state);
      if (state.finished) {
        stopAutoPlay();
        showToast(
          state.deadlockTriggered
            ? `Simulation finished at TS ${state.currentTime} (Deadlock Guard triggered).`
            : `Simulation completed cleanly at TS ${state.currentTime}!`
        );
      }
    } catch (err) {
      stopAutoPlay();
      showToast("Step error: " + err.message, true);
    }
  }

  async function runSilentSimulation() {
    stopAutoPlay();
    try {
      const state = await apiRequest("/api/run", { method: "POST" });
      renderAll(state);
      showToast(`Silent Mode complete at TS ${state.currentTime}. output.txt ready!`);
    } catch (err) {
      showToast("Run error: " + err.message, true);
    }
  }

  async function resetSimulation() {
    stopAutoPlay();
    try {
      const state = await apiRequest("/api/reset", { method: "POST" });
      renderAll(state);
      showToast("Simulation reset to TS 0.");
    } catch (err) {
      showToast("Reset error: " + err.message, true);
    }
  }

  function startAutoPlay() {
    if (!currentState || !currentState.loaded || currentState.finished) return;
    isPlaying = true;
    btnPlay.innerHTML = "&#10074;&#10074; Pause";
    const intervalMs = parseInt(speedSlider.value, 10) || 650;
    clearInterval(playTimer);
    playTimer = setInterval(stepSimulation, intervalMs);
  }

  function stopAutoPlay() {
    isPlaying = false;
    btnPlay.innerHTML = "&#9654; Play";
    clearInterval(playTimer);
    playTimer = null;
  }

  // =========================================================================
  // Render Master Function
  // =========================================================================
  function renderAll(state) {
    currentState = state;

    // Sync sample selector if matching
    if (state.scenarioName) {
      for (const opt of sampleSelect.options) {
        if (opt.value === state.scenarioName) {
          sampleSelect.value = state.scenarioName;
          break;
        }
      }
    }

    // Header clock & status
    tsValue.textContent = `TS ${state.currentTime}`;
    if (!state.loaded) {
      simStatusBadge.textContent = "NO SCENARIO";
      simStatusBadge.className = "status-badge badge-ready";
    } else if (state.finished && state.deadlockTriggered) {
      simStatusBadge.textContent = "FINISHED (DEADLOCK GUARD)";
      simStatusBadge.className = "status-badge badge-deadlock";
    } else if (state.finished) {
      simStatusBadge.textContent = "COMPLETED";
      simStatusBadge.className = "status-badge badge-done";
    } else if (isPlaying) {
      simStatusBadge.textContent = "RUNNING";
      simStatusBadge.className = "status-badge badge-running";
    } else if (state.currentTime === 0) {
      simStatusBadge.textContent = "READY";
      simStatusBadge.className = "status-badge badge-ready";
    } else {
      simStatusBadge.textContent = "PAUSED";
      simStatusBadge.className = "status-badge badge-running";
    }

    const canStep = state.loaded && !state.finished;
    btnStep.disabled = !canStep;
    btnPlay.disabled = !canStep;
    btnRunSilent.disabled = !canStep;
    btnReset.disabled = !state.loaded;
    btnExport.disabled = !state.loaded;

    renderKPIs(state);
    renderNetworkSVG(state);
    renderMatrixOverlay(state);
    renderQueues(state);
    renderWarehouses(state);
    renderFleet(state);
    renderOrdersTables(state);
    renderLogs(state);
  }

  function renderKPIs(state) {
    const k = state.kpis;
    const deliveredTotal = k.fullCount + k.partialCount;
    document.getElementById("kpiRevenue").textContent = `$${k.totalRevenue.toFixed(2)}`;
    document.getElementById("kpiOrdersSub").textContent = `${deliveredTotal} / ${k.totalOrders} orders delivered`;

    document.getElementById("kpiOnTime").textContent = `${k.onTimeRate.toFixed(1)}%`;
    document.getElementById("kpiOnTimeSub").textContent = `${k.onTimeCount} / ${deliveredTotal} on-time (FT <= DueBy)`;

    document.getElementById("kpiAvgWT").textContent = `${k.avgWaitingTime.toFixed(2)} TS`;
    document.getElementById("kpiAvgTransit").textContent = `${k.avgTransitTime.toFixed(2)} TS`;

    document.getElementById("kpiUtil").textContent = `${k.vehicleUtilization.toFixed(1)}%`;
    document.getElementById("kpiUtilSub").textContent = `${k.totalBusyTimesteps} busy vehicle-TS`;

    document.getElementById("bdFull").textContent = `Full: ${k.fullCount}`;
    document.getElementById("bdWait").textContent = `Wait: ${k.waitingCount}`;
    document.getElementById("bdTransit").textContent = `Transit: ${k.inTransitCount}`;
    document.getElementById("bdCancel").textContent = `Cancel: ${k.canceledCount}`;
    document.getElementById("bdUnfilled").textContent = `Unfilled: ${k.unfilledCount}`;
    document.getElementById("kpiClassSub").textContent = `VIP: ${k.vipOrders} • STD: ${k.stdOrders}`;

    document.getElementById("scenarioMeta").textContent = state.loaded
      ? `${state.scenarioName} • ${state.network.W} Warehouses, ${state.network.D} Destinations, ${state.vehicles.length} Vehicles`
      : "No scenario loaded";

    const fw = state.formulaWeights;
    if (fw) {
      document.getElementById("formulaHint").textContent =
        `Score = (${fw.alpha}*Val)/(${fw.beta}*(TS-RT+1)) + ${fw.gamma}*Urg - ${fw.delta}*Load`;
    }
  }

  // =========================================================================
  // Live SVG Road Network & Animated Fleet Renderer
  // =========================================================================
  function renderNetworkSVG(state) {
    const svg = document.getElementById("networkSvg");
    if (!state.loaded || state.network.numNodes === 0) {
      svg.innerHTML = `<text x="410" y="210" text-anchor="middle" fill="#64748b" font-size="14">Load a scenario to inspect the live road network</text>`;
      return;
    }

    const W = state.network.W;
    const numNodes = state.network.numNodes;
    const matrix = state.network.matrix;
    const reroutes = state.network.reroutes || [];

    // Identify warehouse nodes
    const whByNode = new Map();
    state.warehouses.forEach((w) => whByNode.set(w.locationNode, w));

    // Compute clean bipartite/semi-circular node coordinates
    const width = 820;
    const height = 420;
    const nodePos = [];

    const whNodes = [];
    const destNodes = [];
    for (let i = 0; i < numNodes; i++) {
      if (whByNode.has(i) || i < W) whNodes.push(i);
      else destNodes.push(i);
    }

    whNodes.forEach((nodeId, idx) => {
      const count = whNodes.length;
      const y = count === 1 ? height / 2 : 78 + (idx * (height - 156)) / (count - 1);
      const x = count >= 4 && idx % 2 === 1 ? 180 : 120;
      nodePos[nodeId] = { x, y, isWarehouse: true };
    });

    destNodes.forEach((nodeId, idx) => {
      const count = destNodes.length;
      if (count <= 4) {
        const y = count === 1 ? height / 2 : 68 + (idx * (height - 136)) / (count - 1);
        const x = count >= 3 && idx % 2 === 1 ? 650 : 700;
        nodePos[nodeId] = { x, y, isWarehouse: false };
      } else {
        // Place destinations in two tidy columns on the right
        const leftColCount = Math.ceil(count / 2);
        const inLeft = idx < leftColCount;
        const colIdx = inLeft ? idx : idx - leftColCount;
        const colTotal = inLeft ? leftColCount : count - leftColCount;
        const x = inLeft ? 500 : 715;
        const y = colTotal === 1 ? height / 2 : 62 + (colIdx * (height - 124)) / (colTotal - 1);
        nodePos[nodeId] = { x, y, isWarehouse: false };
      }
    });

    // Map rerouted edges for highlighting
    const reroutedMap = new Map();
    reroutes.forEach((rr) => {
      const key1 = `${Math.min(rr.i, rr.j)}-${Math.max(rr.i, rr.j)}`;
      reroutedMap.set(key1, rr);
    });

    // Build SVG markup
    let html = `
      <defs>
        <filter id="glowCyan" x="-30%" y="-30%" width="160%" height="160%">
          <feGaussianBlur stdDeviation="3" result="blur" />
          <feMerge><feMergeNode in="blur" /><feMergeNode in="SourceGraphic" /></feMerge>
        </filter>
        <filter id="glowAmber" x="-30%" y="-30%" width="160%" height="160%">
          <feGaussianBlur stdDeviation="2.5" result="blur" />
          <feMerge><feMergeNode in="blur" /><feMergeNode in="SourceGraphic" /></feMerge>
        </filter>
      </defs>
    `;

    // 1. Draw Warehouse <-> Destination edges (and any rerouted edges)
    const drawnEdges = new Set();
    for (let i = 0; i < numNodes; i++) {
      for (let j = i + 1; j < numNodes; j++) {
        const t = matrix[i][j];
        if (t < 0) continue;
        const key = `${i}-${j}`;
        const isWhToDest = (nodePos[i].isWarehouse !== nodePos[j].isWarehouse);
        const rr = reroutedMap.get(key);
        // To keep larger graphs readable, draw all Warehouse<->Dest edges + any rerouted edge
        if (!isWhToDest && !rr && numNodes > 5) continue;

        drawnEdges.add(key);
        const p1 = nodePos[i];
        const p2 = nodePos[j];

        const strokeColor = rr ? "#f59e0b" : (isWhToDest ? "#2b4269" : "#1e2e4a");
        const strokeWidth = rr ? 2.8 : (isWhToDest ? 1.6 : 1.1);
        const dash = rr ? "" : (isWhToDest ? "" : "4 4");

        html += `<line x1="${p1.x}" y1="${p1.y}" x2="${p2.x}" y2="${p2.y}"
                  stroke="${strokeColor}" stroke-width="${strokeWidth}" ${dash ? `stroke-dasharray="${dash}"` : ""}
                  ${rr ? 'filter="url(#glowAmber)"' : ""} />`;

        // Label position staggered slightly to reduce label overlap
        const frac = 0.36 + ((i * 7 + j * 13) % 5) * 0.07;
        const lx = p1.x + (p2.x - p1.x) * frac;
        const ly = p1.y + (p2.y - p1.y) * frac;
        const labelText = rr ? `${t} (was ${rr.oldTime})` : `${t}`;
        const boxW = rr ? 78 : 26;

        html += `
          <g transform="translate(${lx}, ${ly})">
            <rect x="${-boxW / 2}" y="-10" width="${boxW}" height="19" rx="5"
                  fill="${rr ? "#451a03" : "#0f172a"}"
                  stroke="${rr ? "#f59e0b" : "#334a73"}" stroke-width="1" />
            <text x="0" y="3" text-anchor="middle" font-size="10.5" font-family="Consolas, monospace"
                  font-weight="${rr ? "700" : "600"}" fill="${rr ? "#fbbf24" : "#94a3b8"}">${labelText}</text>
          </g>
        `;
      }
    }

    // 2. Highlight active vehicle routes & draw moving vehicle tokens
    const activeVehicles = state.vehicles.filter(
      (v) => v.status === "Outbound" || v.status === "Returning"
    );

    activeVehicles.forEach((v, idx) => {
      const pFrom = nodePos[v.fromNode];
      const pTo = nodePos[v.toNode];
      if (!pFrom || !pTo) return;

      const isOut = v.status === "Outbound";
      const color = isOut ? "#22d3ee" : "#c084fc";

      // Active route highlight line
      html += `<line x1="${pFrom.x}" y1="${pFrom.y}" x2="${pTo.x}" y2="${pTo.y}"
                stroke="${color}" stroke-width="3" stroke-opacity="0.72"
                ${isOut ? "" : 'stroke-dasharray="7 5"'} />`;

      // Progress interpolation along route
      const totalDur = Math.max(1, v.eta - v.legStartTime);
      const elapsed = Math.max(0, state.currentTime - v.legStartTime);
      // Keep visually between 16% and 88% while in transit so it never overlaps node center
      const rawFrac = Math.min(1, elapsed / totalDur);
      const frac = 0.18 + rawFrac * 0.68;

      // Slight perpendicular offset if multiple vehicles share an edge
      const dx = pTo.x - pFrom.x;
      const dy = pTo.y - pFrom.y;
      const len = Math.hypot(dx, dy) || 1;
      const offset = ((idx % 3) - 1) * 14;
      const vx = pFrom.x + dx * frac + (-dy / len) * offset;
      const vy = pFrom.y + dy * frac + (dx / len) * offset;

      const badgeLabel = `V${v.vid} ${v.type}` + (isOut && v.currentOrderID >= 0 ? ` #${v.currentOrderID}` : " RET");
      const badgeW = Math.max(66, badgeLabel.length * 7.2 + 12);

      html += `
        <g transform="translate(${vx}, ${vy})" filter="url(#glowCyan)">
          <rect x="${-badgeW / 2}" y="-14" width="${badgeW}" height="24" rx="12"
                fill="${isOut ? "#083344" : "#2e1065"}" stroke="${color}" stroke-width="1.8" />
          <text x="0" y="2" text-anchor="middle" font-size="10.5" font-weight="700"
                font-family="Consolas, monospace" fill="#f8fafc">${escapeHtml(badgeLabel)}</text>
        </g>
      `;
    });

    // 3. Draw Warehouse & Destination Nodes
    for (let i = 0; i < numNodes; i++) {
      const p = nodePos[i];
      if (!p) continue;

      if (p.isWarehouse) {
        const wh = whByNode.get(i);
        const wid = wh ? wh.wid : i;
        const availAtWh = state.vehicles.filter(
          (v) => v.homeWID === wid && v.status === "Available"
        ).length;
        const maintAtWh = state.vehicles.filter(
          (v) => v.homeWID === wid && v.status === "Maintenance"
        ).length;

        html += `
          <g transform="translate(${p.x}, ${p.y})">
            <rect x="-34" y="-26" width="68" height="52" rx="12"
                  fill="#064e3b" stroke="#10b981" stroke-width="2.2" />
            <text x="0" y="-4" text-anchor="middle" font-size="13" font-weight="800" fill="#ecfdf5">W${wid}</text>
            <text x="0" y="12" text-anchor="middle" font-size="10" font-family="Consolas, monospace" fill="#6ee7b7">Node N${i}</text>
            <text x="0" y="39" text-anchor="middle" font-size="10" fill="#94a3b8">
              Idle: ${availAtWh}${maintAtWh > 0 ? ` • Maint: ${maintAtWh}` : ""}
            </text>
          </g>
        `;
      } else {
        const waitingForDest =
          state.vipQueue.filter((o) => o.destNode === i).length +
          state.stdQueue.filter((o) => o.destNode === i).length;
        const deliveredToDest = state.deliveredOrders.filter((o) => o.destNode === i).length;

        html += `
          <g transform="translate(${p.x}, ${p.y})">
            <circle r="24" fill="#1e1b4b" stroke="#818cf8" stroke-width="2.2" />
            <text x="0" y="-2" text-anchor="middle" font-size="12.5" font-weight="800" fill="#eef2ff">N${i}</text>
            <text x="0" y="11" text-anchor="middle" font-size="9.5" fill="#a5b4fc">DEST</text>
            <text x="0" y="37" text-anchor="middle" font-size="10" fill="#94a3b8">
              Done: ${deliveredToDest}${waitingForDest > 0 ? ` • Wait: ${waitingForDest}` : ""}
            </text>
          </g>
        `;
      }
    }

    svg.innerHTML = html;
  }

  function renderMatrixOverlay(state) {
    if (!showMatrix || !state.loaded) {
      matrixOverlay.classList.add("hidden");
      return;
    }
    matrixOverlay.classList.remove("hidden");

    const mat = state.network.matrix;
    const reroutes = state.network.reroutes || [];
    const reroutedSet = new Set();
    reroutes.forEach((r) => {
      reroutedSet.add(`${r.i}-${r.j}`);
      reroutedSet.add(`${r.j}-${r.i}`);
    });

    let html = `<div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:10px;">
      <strong>Dynamic Road Network Travel-Time Matrix T[i][j]</strong>
      <span style="color:#94a3b8;font-size:11.5px;">O(1) lookup &amp; O(1) Reroute ('U') updates</span>
    </div><table class="matrix-table"><thead><tr><th>Node</th>`;
    for (let c = 0; c < mat.length; c++) {
      html += `<th>N${c}${c < state.network.W ? " (W)" : ""}</th>`;
    }
    html += `</tr></thead><tbody>`;
    for (let r = 0; r < mat.length; r++) {
      html += `<tr><th>N${r}${r < state.network.W ? " (W)" : ""}</th>`;
      for (let c = 0; c < mat[r].length; c++) {
        const isRR = reroutedSet.has(`${r}-${c}`);
        html += `<td class="${isRR ? "matrix-cell-rerouted" : ""}">${mat[r][c]}</td>`;
      }
      html += `</tr>`;
    }
    html += `</tbody></table>`;
    matrixOverlay.innerHTML = html;
  }

  // =========================================================================
  // Live Queues & Upcoming Events
  // =========================================================================
  function renderQueues(state) {
    // VIP Priority Queue
    const vipEl = document.getElementById("vipQueueList");
    document.getElementById("vipCount").textContent = state.vipQueue.length;
    if (state.vipQueue.length === 0) {
      vipEl.innerHTML = `<div class="empty-note">No waiting VIP orders.</div>`;
    } else {
      vipEl.innerHTML = state.vipQueue
        .map((o) => {
          const refTag = o.requiresRef ? `<span class="tag tag-ref">REF TTL:${o.minTTL}</span>` : "";
          return `
            <div class="queue-item vip-card">
              <div>
                <strong>Order #${o.orderID}</strong> &rarr; N${o.destNode} ${refTag}
                <div class="v-meta">RT:${o.rt} &bull; Due:${o.dueBy} &bull; Val:$${o.orderValue.toFixed(0)} &bull; Load:${o.totalLoad.toFixed(1)}</div>
              </div>
              <span class="score-pill">${o.priorityScore.toFixed(1)}</span>
            </div>
          `;
        })
        .join("");
    }

    // STD FIFO Queue
    const stdEl = document.getElementById("stdQueueList");
    document.getElementById("stdCount").textContent = state.stdQueue.length;
    if (state.stdQueue.length === 0) {
      stdEl.innerHTML = `<div class="empty-note">No waiting Standard orders.</div>`;
    } else {
      stdEl.innerHTML = state.stdQueue
        .map((o) => {
          const refTag = o.requiresRef ? `<span class="tag tag-ref">REF TTL:${o.minTTL}</span>` : "";
          return `
            <div class="queue-item std-card">
              <div>
                <strong>Order #${o.orderID}</strong> &rarr; N${o.destNode} ${refTag}
                <div class="v-meta">RT:${o.rt} &bull; Due:${o.dueBy} &bull; Val:$${o.orderValue.toFixed(0)} &bull; Load:${o.totalLoad.toFixed(1)}</div>
              </div>
              <span class="pill pill-slate">FCFS</span>
            </div>
          `;
        })
        .join("");
    }

    // Upcoming Events Queue
    const evEl = document.getElementById("eventQueueList");
    document.getElementById("eventCount").textContent = state.upcomingEvents.length;
    if (state.upcomingEvents.length === 0) {
      evEl.innerHTML = `<div class="empty-note">Event Queue empty.</div>`;
    } else {
      evEl.innerHTML = state.upcomingEvents
        .map(
          (ev) => `
          <div class="queue-item ev-${escapeHtml(ev.type)}">
            <div>${escapeHtml(ev.description)}</div>
            <span class="pill pill-purple">TS ${ev.ts}</span>
          </div>
        `
        )
        .join("");
    }
  }

  // =========================================================================
  // Warehouse Inventory Panel
  // =========================================================================
  function renderWarehouses(state) {
    const grid = document.getElementById("warehouseGrid");
    if (!state.warehouses || state.warehouses.length === 0) {
      grid.innerHTML = `<div class="empty-note">No warehouses loaded.</div>`;
      return;
    }

    // Scale progress bars smoothly relative to max observed stock (min 20)
    let maxQty = 20;
    state.warehouses.forEach((w) => {
      w.inventory.forEach((item) => {
        if (item.qty > maxQty) maxQty = item.qty;
      });
    });

    grid.innerHTML = state.warehouses
      .map((w) => {
        const rows = w.inventory
          .map((item) => {
            const pct = Math.min(100, (item.qty / maxQty) * 100);
            const barClass = item.qty === 0 ? "bar-zero" : item.qty <= 4 ? "bar-low" : "bar-ok";
            const warn =
              item.qty === 0
                ? `<span class="text-rose">OUT</span>`
                : item.qty <= 4
                ? `<span class="text-amber">LOW</span>`
                : "";
            const refBadge = item.isPerishable
              ? `<span style="color:#22d3ee;font-size:10px;">[REF TTL:${item.ttl}]</span>`
              : "";
            return `
              <div class="inv-row">
                <div class="inv-row-top">
                  <span>I${item.itemID}: ${escapeHtml(item.name)} ${refBadge}</span>
                  <span>${warn} <strong>${item.qty}</strong></span>
                </div>
                <div class="inv-bar-bg">
                  <div class="inv-bar-fill ${barClass}" style="width:${item.qty === 0 ? 4 : pct}%"></div>
                </div>
              </div>
            `;
          })
          .join("");

        return `
          <div class="wh-card">
            <div class="wh-card-header">
              <span class="wh-title">Warehouse W${w.wid} (N${w.locationNode})</span>
              <span class="pill pill-emerald">Dispatched: ${w.dispatchCount}</span>
            </div>
            ${rows}
          </div>
        `;
      })
      .join("");
  }

  // =========================================================================
  // Fleet Status Columns
  // =========================================================================
  function renderFleet(state) {
    const container = document.getElementById("fleetColumns");
    const groups = [
      { key: "Available", title: "Available", color: "text-emerald" },
      { key: "Outbound", title: "Outbound", color: "text-cyan" },
      { key: "Returning", title: "Returning", color: "text-purple" },
      { key: "Maintenance", title: "Maintenance", color: "text-amber" },
    ];

    container.innerHTML = groups
      .map((g) => {
        const list = state.vehicles.filter((v) => v.status === g.key);
        const cards =
          list.length === 0
            ? `<div class="empty-note">None</div>`
            : list
                .map((v) => {
                  const typeBadge =
                    v.type === "REF"
                      ? `<span class="v-badge-ref">REF</span>`
                      : `<span class="v-badge-std">STD</span>`;

                  let detail = `Home: W${v.homeWID} • Cap: ${v.capacity} • Spd: ${v.speed}x`;
                  let etaHtml = "";
                  if (v.status === "Outbound") {
                    etaHtml = `<div class="text-cyan">Order #${v.currentOrderID} &rarr; N${v.toNode} (ETA TS ${v.eta})</div>`;
                  } else if (v.status === "Returning") {
                    etaHtml = `<div class="text-purple">Returning &rarr; W${v.homeWID} (ETA TS ${v.eta})</div>`;
                  } else if (v.status === "Maintenance") {
                    etaHtml = `<div class="text-amber">Service ends TS ${v.eta}</div>`;
                  }
                  const queuedMaint =
                    v.pendingMaintenance > 0
                      ? `<div class="text-amber">Maint queued: ${v.pendingMaintenance} TS</div>`
                      : "";

                  return `
                    <div class="v-card">
                      <div class="v-card-top">
                        <span>V${v.vid}</span>
                        ${typeBadge}
                      </div>
                      <div class="v-meta">${detail}</div>
                      ${etaHtml}
                      ${queuedMaint}
                      <div class="v-meta">Busy: ${v.busyTimesteps} TS</div>
                    </div>
                  `;
                })
                .join("");

        return `
          <div class="fleet-col">
            <div class="fleet-col-header">
              <span class="${g.color}">${g.title}</span>
              <span class="count-badge">${list.length}</span>
            </div>
            ${cards}
          </div>
        `;
      })
      .join("");
  }

  // =========================================================================
  // Delivered & Terminal Orders Tables
  // =========================================================================
  function renderOrdersTables(state) {
    const deliveredBody = document.getElementById("deliveredTableBody");
    const terminalBody = document.getElementById("terminalTableBody");

    const delivered = state.deliveredOrders || [];
    const terminal = [...(state.canceledOrders || []), ...(state.unfilledOrders || [])];

    document.getElementById("tabDeliveredCount").textContent = delivered.length;
    document.getElementById("tabTerminalCount").textContent = terminal.length;

    if (delivered.length === 0) {
      deliveredBody.innerHTML = `<tr><td colspan="11" class="empty-note">No delivered orders yet. Click Next Step or Play.</td></tr>`;
    } else {
      deliveredBody.innerHTML = delivered
        .map((o) => {
          const clsBadge =
            o.priorityClass === "VIP"
              ? `<span class="tag tag-vip">VIP</span>`
              : `<span class="tag tag-std">STD</span>`;
          const slaBadge = o.onTime
            ? `<span class="pill pill-emerald">ON-TIME</span>`
            : `<span class="pill pill-rose">LATE (Due ${o.dueBy})</span>`;
          return `
            <tr>
              <td><strong>${o.ft}</strong></td>
              <td>#${o.orderID}</td>
              <td>${clsBadge}</td>
              <td>${o.rt}</td>
              <td>${o.wt}</td>
              <td>${o.transitTime}</td>
              <td>W${o.assignedWID}</td>
              <td>V${o.assignedVID}</td>
              <td>${escapeHtml(o.filled)}</td>
              <td class="text-emerald">$${o.orderValue.toFixed(2)}</td>
              <td>${slaBadge}</td>
            </tr>
          `;
        })
        .join("");
    }

    if (terminal.length === 0) {
      terminalBody.innerHTML = `<tr><td colspan="8" class="empty-note">No canceled or unfilled orders.</td></tr>`;
    } else {
      terminalBody.innerHTML = terminal
        .map((o) => {
          const statusPill =
            o.status === "Canceled"
              ? `<span class="pill pill-rose">Canceled</span>`
              : `<span class="pill pill-amber">Unfilled</span>`;
          return `
            <tr>
              <td>#${o.orderID}</td>
              <td>${escapeHtml(o.priorityClass)}</td>
              <td>${o.rt}</td>
              <td>N${o.destNode}</td>
              <td>${o.dueBy}</td>
              <td>$${o.orderValue.toFixed(2)}</td>
              <td>${statusPill}</td>
              <td>${escapeHtml(o.unfilledReason || "Canceled by customer event (C)")}</td>
            </tr>
          `;
        })
        .join("");
    }
  }

  // =========================================================================
  // Activity Log
  // =========================================================================
  function renderLogs(state) {
    const logEl = document.getElementById("activityLog");
    const logs = state.historyLogs || [];
    if (logs.length === 0) {
      logEl.innerHTML = `<div class="empty-note">Engine logs will appear here.</div>`;
      return;
    }

    // Show newest entries first so latest timestep is immediately visible
    const reversed = [...logs].reverse();
    logEl.innerHTML = reversed
      .map((line) => {
        let cls = "log-line";
        if (line.includes("DELIVERED")) cls += " log-delivered";
        else if (line.includes("DISPATCHED")) cls += " log-dispatched";
        else if (line.includes("REROUTE")) cls += " log-reroute";
        else if (line.includes("RESTOCK")) cls += " log-restock";
        else if (line.includes("CANCELED")) cls += " log-cancel";
        else if (line.includes("MAINTENANCE")) cls += " log-maint";
        else if (line.includes("DEADLOCK") || line.includes("UNFILLED")) cls += " log-deadlock";
        return `<div class="${cls}">${escapeHtml(line)}</div>`;
      })
      .join("");
  }

  // =========================================================================
  // Event Listeners
  // =========================================================================
  btnLoadSample.addEventListener("click", loadSelectedSample);
  sampleSelect.addEventListener("change", loadSelectedSample);

  fileInput.addEventListener("change", (e) => {
    const file = e.target.files[0];
    if (file) {
      uploadCustomFile(file);
      fileInput.value = "";
    }
  });

  btnStep.addEventListener("click", stepSimulation);
  btnRunSilent.addEventListener("click", runSilentSimulation);
  btnReset.addEventListener("click", resetSimulation);

  btnPlay.addEventListener("click", () => {
    if (isPlaying) stopAutoPlay();
    else startAutoPlay();
  });

  speedSlider.addEventListener("input", () => {
    speedValue.textContent = `${speedSlider.value}ms`;
    if (isPlaying) startAutoPlay();
  });

  btnExport.addEventListener("click", () => {
    window.location.href = "/api/export";
  });

  btnToggleMatrix.addEventListener("click", () => {
    showMatrix = !showMatrix;
    btnToggleMatrix.textContent = showMatrix ? "Hide Matrix" : "Matrix T[i][j]";
    if (currentState) renderMatrixOverlay(currentState);
  });

  document.querySelectorAll(".tab-btn").forEach((btn) => {
    btn.addEventListener("click", () => {
      document.querySelectorAll(".tab-btn").forEach((b) => b.classList.remove("active"));
      btn.classList.add("active");
      const tab = btn.dataset.tab;
      document.getElementById("deliveredTab").classList.toggle("hidden", tab !== "delivered");
      document.getElementById("terminalTab").classList.toggle("hidden", tab !== "terminal");
    });
  });

  // Keyboard shortcuts for smooth oral defense demo
  document.addEventListener("keydown", (e) => {
    if (e.target.tagName === "INPUT" || e.target.tagName === "SELECT") return;
    if (e.code === "ArrowRight") {
      e.preventDefault();
      stepSimulation();
    } else if (e.code === "Space") {
      e.preventDefault();
      if (isPlaying) stopAutoPlay();
      else startAutoPlay();
    }
  });

  // Boot
  (async function init() {
    await loadSamplesList();
    await fetchState();
  })();
})();
