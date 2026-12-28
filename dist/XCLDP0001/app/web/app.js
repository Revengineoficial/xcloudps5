(function () {
  "use strict";

  var TAB_ORDER = ["inicio", "free", "gamepass", "remote", "controle", "config"];
  var BUTTON_NAMES = [
    "× / A", "○ / B", "□ / X", "△ / Y",
    "L1 / LB", "R1 / RB", "L2 / LT", "R2 / RT",
    "Share", "Options", "L3", "R3",
    "↑", "↓", "←", "→", "PS"
  ];

  var state = {
    catalog: { app: {}, regions: [], locales: [], sections: [], entries: [] },
    settings: {
      region: "auto",
      locale: "pt-BR",
      quality: "1080p",
      deadzone: 0.10,
      exitCombo: "L1+R1+Options",
      swapAB: false,
      favorites: [],
      recent: []
    },
    activeTab: "inicio",
    search: "",
    padFocusIdx: -1,
    lastPadPress: 0,
    pingHistory: [],
    lastPingMs: null
  };
  for (var pi = 0; pi < 36; pi++) state.pingHistory.push(0);

  var mainEl = document.getElementById("mainContent");
  var statusTextEl = document.getElementById("statusText");
  var pingPillEl = document.getElementById("pingPill");
  var regionPillEl = document.getElementById("regionPill");
  var modePillEl = document.getElementById("modePill");
  var searchInput = document.getElementById("searchInput");

  function toArray(nl) { return Array.prototype.slice.call(nl || []); }
  function esc(s) {
    return String(s === null || s === undefined ? "" : s)
      .replace(/&/g, "&amp;").replace(/</g, "&lt;")
      .replace(/>/g, "&gt;").replace(/"/g, "&quot;").replace(/'/g, "&#39;");
  }
  function toast(msg) {
    var st = document.getElementById("toastStack");
    var el = document.createElement("div");
    el.className = "toast"; el.textContent = msg;
    st.appendChild(el);
    setTimeout(function () { if (el.parentNode) el.parentNode.removeChild(el); }, 3200);
  }
  function httpReq(method, url, body, cb) {
    var xhr = new XMLHttpRequest();
    xhr.open(method, url, true);
    if (body !== null && body !== undefined) xhr.setRequestHeader("Content-Type", "application/json");
    xhr.onreadystatechange = function () {
      if (xhr.readyState !== 4) return;
      if (xhr.status >= 200 && xhr.status < 300) {
        try { cb(null, JSON.parse(xhr.responseText || "{}")); } catch (e) { cb(e); }
      } else { cb(new Error("HTTP " + xhr.status)); }
    };
    xhr.onerror = function () { cb(new Error("Rede indisponível")); };
    xhr.send(body !== null && body !== undefined ? JSON.stringify(body) : null);
  }

  function persistSettings() {
    try { localStorage.setItem("xcloudps5_cfg", JSON.stringify(state.settings)); } catch (e) {}
    httpReq("POST", "/api/settings", state.settings, function () {});
    regionPillEl.textContent = String(state.settings.region || "auto").toUpperCase();
  }

  function applyXboxUrlLocale(url) {
    if (url.indexOf("https://www.xbox.com/play") === 0 && state.settings.locale && state.settings.locale !== "en-US") {
      return url.replace("https://www.xbox.com/play", "https://www.xbox.com/" + state.settings.locale + "/play");
    }
    return url;
  }

  function isFav(id) { return state.settings.favorites.indexOf(id) !== -1; }
  function toggleFav(id) {
    var idx = state.settings.favorites.indexOf(id);
    if (idx === -1) state.settings.favorites.push(id);
    else state.settings.favorites.splice(idx, 1);
    persistSettings();
  }
  function recordRecent(id) {
    var r = state.settings.recent.filter(function (x) { return x !== id; });
    r.unshift(id);
    state.settings.recent = r.slice(0, 6);
    persistSettings();
  }

  function measurePing() {
    var t0 = (window.performance && performance.now) ? performance.now() : Date.now();
    httpReq("GET", "/api/ping", null, function (err) {
      if (err) { pingPillEl.textContent = "Offline"; return; }
      var ms = Math.max(1, Math.round(((window.performance && performance.now) ? performance.now() : Date.now()) - t0));
      state.lastPingMs = ms;
      state.pingHistory.push(ms);
      if (state.pingHistory.length > 36) state.pingHistory.shift();
      pingPillEl.textContent = "Ping: " + ms + " ms";
      drawPingChart();
    });
  }

  function drawPingChart() {
    var c = document.getElementById("pingChart");
    if (!c || !c.getContext) return;
    var ctx = c.getContext("2d");
    var w = c.width, h = c.height;
    ctx.clearRect(0, 0, w, h);
    var data = state.pingHistory;
    var maxV = 20;
    for (var i = 0; i < data.length; i++) if (data[i] > maxV) maxV = data[i];
    ctx.beginPath();
    for (var k = 0; k < data.length; k++) {
      var x = (k / (data.length - 1)) * w;
      var y = h - (data[k] / maxV) * (h - 14) - 6;
      if (k === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    }
    ctx.strokeStyle = "#34d399";
    ctx.lineWidth = 2.4;
    ctx.stroke();
  }

  function drawStick(canvasId, ax, ay) {
    var c = document.getElementById(canvasId);
    if (!c || !c.getContext) return;
    var ctx = c.getContext("2d");
    var w = c.width, r = w / 2 - 4, cx = w / 2, cy = w / 2;
    ctx.clearRect(0, 0, w, w);
    /* Outer ring */
    ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2);
    ctx.strokeStyle = "rgba(255,255,255,0.22)"; ctx.lineWidth = 2; ctx.stroke();
    /* Deadzone ring */
    var dz = Number(state.settings.deadzone || 0.1);
    ctx.beginPath(); ctx.arc(cx, cy, r * dz, 0, Math.PI * 2);
    ctx.fillStyle = "rgba(16,185,129,0.18)"; ctx.fill();
    ctx.strokeStyle = "#34d399"; ctx.lineWidth = 1.5; ctx.stroke();
    /* Stick dot */
    var mag = Math.sqrt(ax * ax + ay * ay);
    var active = mag > dz;
    ctx.beginPath(); ctx.arc(cx + ax * r, cy + ay * r, 8, 0, Math.PI * 2);
    ctx.fillStyle = active ? "#34d399" : "#94a3b8"; ctx.fill();
  }

  function toggleFullscreen() {
    var d = document, el = d.documentElement;
    if (!d.fullscreenElement && !d.webkitFullscreenElement) {
      if (el.requestFullscreen) el.requestFullscreen();
      else if (el.webkitRequestFullscreen) el.webkitRequestFullscreen();
    } else {
      if (d.exitFullscreen) d.exitFullscreen();
      else if (d.webkitExitFullscreen) d.webkitExitFullscreen();
    }
  }

  function setTab(tab) {
    if (TAB_ORDER.indexOf(tab) === -1) return;
    state.activeTab = tab; state.padFocusIdx = -1;
    toArray(document.querySelectorAll(".nav-tab")).forEach(function (b) {
      var a = b.getAttribute("data-tab") === tab;
      b.className = a ? "nav-tab active" : "nav-tab";
    });
    render();
    window.scrollTo(0, 0);
  }

  function filterEntries(sectionId) {
    var q = state.search.toLowerCase().replace(/^\s+|\s+$/g, "");
    return (state.catalog.entries || []).filter(function (e) {
      if (sectionId && e.section !== sectionId) return false;
      if (!q) return true;
      var hay = [e.title, e.subtitle, e.access, e.badge, (e.tags || []).join(" ")].join(" ").toLowerCase();
      return hay.indexOf(q) !== -1;
    });
  }

  function renderCard(e) {
    var tags = (e.tags || []).slice(0, 4).map(function (t) { return '<span class="tag">' + esc(t) + "</span>"; }).join("");
    var fav = isFav(e.id);
    return (
      '<article class="card" tabindex="0" data-entry-id="' + esc(e.id) + '">' +
        '<div class="card-cover-wrap">' +
          '<img class="card-cover" src="' + esc(e.image) + '" alt="' + esc(e.title) + '" />' +
          '<span class="card-badge">' + esc(e.badge) + "</span>" +
          '<button class="fav-btn ' + (fav ? "active" : "") + '" data-fav-id="' + esc(e.id) + '" title="Favoritar">' + (fav ? "★" : "☆") + "</button>" +
        "</div>" +
        '<div class="card-body">' +
          "<h3>" + esc(e.title) + "</h3>" +
          '<p class="card-sub">' + esc(e.subtitle) + "</p>" +
          '<div class="tag-row">' + tags + "</div>" +
          '<div class="card-foot"><span>' + esc(e.access) + "</span><strong>Abrir ↗</strong></div>" +
        "</div>" +
      "</article>"
    );
  }

  function renderInicio() {
    var all = filterEntries(null);
    var featured = all.filter(function (e) { return e.featured; });
    var favs = (state.catalog.entries || []).filter(function (e) { return isFav(e.id); });
    var recents = state.settings.recent.map(function (id) {
      return (state.catalog.entries || []).filter(function (e) { return e.id === id; })[0];
    }).filter(Boolean);

    mainEl.innerHTML =
      '<section class="hero">' +
        '<div class="hero-copy">' +
          '<span class="eyebrow">Estilo GR33N (PS3) + Better xCloud • Single-ELF Nativo</span>' +
          "<h1>Xbox Cloud Gaming<br/>Pro no seu PS5.</h1>" +
          "<p>Central completa em C11 com calibração de <strong>deadzone DualSense</strong>, seleção de <strong>região e idioma</strong>, " +
          "atalho de saída, <strong>favoritos e recentes</strong>, monitor de latência ao vivo e acesso direto aos serviços oficiais Xbox Cloud Gaming &amp; Remote Play.</p>" +
          '<div class="hero-actions">' +
            '<a class="btn btn-primary" href="' + esc(applyXboxUrlLocale("https://www.xbox.com/play")) + '" target="_blank" rel="noopener noreferrer">Iniciar Xbox Cloud</a>' +
            '<button class="btn btn-ghost" data-jump="free">Grátis na Nuvem</button>' +
            '<button class="btn btn-ghost" data-jump="remote">Remote Play (Sem Filas)</button>' +
            '<button class="btn btn-ghost" data-jump="controle">Calibrar DualSense</button>' +
          "</div>" +
        "</div>" +
        '<div class="hero-art"><img src="/assets/icon0.png" alt="Logo xcloudps5" /></div>' +
      "</section>" +
      '<div class="stats-row">' +
        '<div class="stat-box"><div class="stat-k">Região Alvo</div><div class="stat-v">' + esc(String(state.settings.region).toUpperCase()) + "</div></div>" +
        '<div class="stat-box"><div class="stat-k">Idioma</div><div class="stat-v">' + esc(state.settings.locale) + "</div></div>" +
        '<div class="stat-box"><div class="stat-k">Perfil de Vídeo</div><div class="stat-v">' + esc(state.settings.quality) + "</div></div>" +
        '<div class="stat-box"><div class="stat-k">Deadzone DualSense</div><div class="stat-v">' + Math.round(Number(state.settings.deadzone) * 100) + "%</div></div>" +
      "</div>" +
      '<div class="notice"><strong>Uso oficial:</strong> Este cliente não burla pagamento, assinatura ou limites de tempo da Microsoft. Jogos <strong>Free-to-Play</strong> rodam grátis com conta Microsoft; <strong>Game Pass</strong> exige assinatura ativa; <strong>Remote Play</strong> usa o seu próprio console Xbox em casa.</div>' +
      (favs.length ? '<div class="section-head"><h2>Seus Favoritos (★)</h2></div><div class="cards-grid">' + favs.map(renderCard).join("") + "</div>" : "") +
      (recents.length ? '<div class="section-head"><h2>Acessados Recentemente</h2></div><div class="cards-grid">' + recents.map(renderCard).join("") + "</div>" : "") +
      '<div class="section-head"><h2>Acesso Rápido</h2><p>Portais oficiais otimizados para navegação por controle DualSense.</p></div>' +
      '<div class="cards-grid">' + featured.map(renderCard).join("") + "</div>";

    toArray(mainEl.querySelectorAll("[data-jump]")).forEach(function (b) {
      b.addEventListener("click", function () { setTab(b.getAttribute("data-jump")); });
    });
  }

  function renderSection(secId) {
    var sec = { label: secId, description: "" };
    (state.catalog.sections || []).forEach(function (s) { if (s.id === secId) sec = s; });
    var list = filterEntries(secId);
    var note = secId === "gamepass"
      ? '<div class="notice notice-amber"><strong>Assinatura oficial obrigatória:</strong> Para iniciar jogos do Game Pass na nuvem, sua conta Microsoft precisa de <strong>Xbox Game Pass Ultimate</strong> ativo.</div>'
      : (secId === "remote" ? '<div class="notice"><strong>Seu próprio Xbox como servidor:</strong> Com Remote Play você joga sem assinatura paga e sem filas públicas usando seu console em casa.</div>' : "");
    mainEl.innerHTML =
      '<div class="section-head"><h2>' + esc(sec.label) + " (" + list.length + ")</h2><p>" + esc(sec.description) + "</p></div>" +
      note + '<div class="cards-grid">' + list.map(renderCard).join("") + "</div>";
  }

  function renderControle() {
    var keys = BUTTON_NAMES.map(function (b, i) { return '<span class="pad-key" id="padBtn_' + i + '">' + esc(b) + "</span>"; }).join("");
    mainEl.innerHTML =
      '<div class="section-head"><h2>Calibração DualSense &amp; Latência</h2><p>Estilo GR33N (PS3): visualize zona morta (deadzone), gatilhos analógicos L2/R2 e ping local.</p></div>' +
      '<div class="two-col">' +
        '<div class="panel">' +
          '<strong id="padStatus">Pressione qualquer botão no controle DualSense...</strong>' +
          '<div class="sticks-row">' +
            '<div class="stick-card"><canvas class="stick-canvas" id="stickL" width="128" height="128"></canvas><div class="muted">L3 Stick</div></div>' +
            '<div class="stick-card"><canvas class="stick-canvas" id="stickR" width="128" height="128"></canvas><div class="muted">R3 Stick</div></div>' +
          "</div>" +
          '<label>Deadzone dos Analógicos: <strong id="dzVal">' + Math.round(state.settings.deadzone * 100) + '%</strong><input type="range" id="dzRange" min="0" max="0.35" step="0.01" value="' + esc(state.settings.deadzone) + '" /></label>' +
          '<div class="muted">Gatilho L2: <span id="ltVal">0%</span></div><div class="trigger-bar"><div class="trigger-fill" id="ltBar" style="width:0%"></div></div>' +
          '<div class="muted">Gatilho R2: <span id="rtVal">0%</span></div><div class="trigger-bar"><div class="trigger-fill" id="rtBar" style="width:0%"></div></div>' +
        "</div>" +
        '<div class="panel">' +
          '<div style="display:flex;justify-content:space-between;align-items:center"><strong>Monitor de Latência Local</strong><button class="btn btn-primary btn-sm" id="repingBtn">Testar Agora</button></div>' +
          '<p class="muted" style="margin:6px 0 8px">Atual: <strong>' + (state.lastPingMs ? state.lastPingMs + " ms" : "—") + "</strong></p>" +
          '<canvas id="pingChart" width="420" height="95"></canvas>' +
          '<h3 style="margin:16px 0 6px;font-size:1rem">Botões mapeados (DualSense → Xbox)</h3>' +
          '<div class="pad-grid">' + keys + "</div>" +
        "</div>" +
      "</div>";

    drawStick("stickL", 0, 0);
    drawStick("stickR", 0, 0);
    drawPingChart();
    document.getElementById("dzRange").addEventListener("input", function (e) {
      state.settings.deadzone = Number(e.target.value);
      document.getElementById("dzVal").textContent = Math.round(state.settings.deadzone * 100) + "%";
      persistSettings();
    });
    document.getElementById("repingBtn").addEventListener("click", function () { measurePing(); toast("Latência medida!"); });
  }

  function renderConfig() {
    var regOpts = (state.catalog.regions || []).map(function (r) {
      return '<option value="' + esc(r.id) + '"' + (state.settings.region === r.id ? " selected" : "") + ">" + esc(r.label) + "</option>";
    }).join("");
    var locOpts = (state.catalog.locales || []).map(function (l) {
      return '<option value="' + esc(l.id) + '"' + (state.settings.locale === l.id ? " selected" : "") + ">" + esc(l.label) + "</option>";
    }).join("");
    mainEl.innerHTML =
      '<div class="section-head"><h2>Configurações &amp; Login Oficial Microsoft</h2><p>Preferências salvas localmente no navegador e em <code>/data/xcloudps5/settings.json</code> no PS5.</p></div>' +
      '<div class="two-col">' +
        '<div class="panel">' +
          '<h3 style="margin:0 0 12px">Preferências de Stream</h3>' +
          '<form class="form-grid" id="cfgForm">' +
            '<label>Região preferida xCloud<select name="region">' + regOpts + "</select></label>" +
            '<label>Idioma do portal Xbox<select name="locale">' + locOpts + "</select></label>" +
            '<label>Perfil de qualidade (referência)<select name="quality">' +
              '<option value="Auto"' + (state.settings.quality === "Auto" ? " selected" : "") + ">Auto (Recomendado)</option>" +
              '<option value="1080p"' + (state.settings.quality === "1080p" ? " selected" : "") + ">1080p Alto Bitrate (Cabo Ethernet)</option>" +
              '<option value="720p"' + (state.settings.quality === "720p" ? " selected" : "") + ">720p Estável (Menor Latência)</option>" +
            "</select></label>" +
            '<label class="checkbox-row"><input type="checkbox" name="swapAB"' + (state.settings.swapAB ? " checked" : "") + " />Inverter confirmação ○ / ×</label>" +
            '<button class="btn btn-primary" type="submit">Salvar Preferências</button>' +
          "</form>" +
        "</div>" +
        '<div class="panel">' +
          '<h3 style="margin:0 0 8px">Autenticação Oficial Microsoft (Device Link)</h3>' +
          '<p class="muted">Assim como no <strong>GR33N (PS3)</strong>, faça login apenas nas páginas oficiais da Microsoft usando seu celular ou navegador — este app nunca pede nem armazena sua senha.</p>' +
          '<p><a class="btn btn-primary" href="https://www.microsoft.com/link" target="_blank" rel="noopener noreferrer">Abrir microsoft.com/link ↗</a></p>' +
          '<p><a class="btn btn-ghost" href="' + esc(applyXboxUrlLocale("https://www.xbox.com/play")) + '" target="_blank" rel="noopener noreferrer">Abrir Xbox Cloud Gaming ↗</a></p>' +
          '<p class="muted">Atalho de retorno no launcher: <strong>' + esc(state.settings.exitCombo) + "</strong></p>" +
        "</div>" +
      "</div>";

    document.getElementById("cfgForm").addEventListener("submit", function (e) {
      e.preventDefault();
      var f = e.target;
      state.settings.region = f.elements.region.value;
      state.settings.locale = f.elements.locale.value;
      state.settings.quality = f.elements.quality.value;
      state.settings.swapAB = Boolean(f.elements.swapAB.checked);
      persistSettings();
      document.getElementById("topLaunchBtn").href = applyXboxUrlLocale("https://www.xbox.com/play");
      toast("Configurações salvas!");
    });
  }

  function openDetail(id) {
    var entry = (state.catalog.entries || []).filter(function (e) { return e.id === id; })[0];
    if (!entry) return;
    var url = applyXboxUrlLocale(entry.url);
    document.getElementById("detailBody").innerHTML =
      '<img class="detail-cover" src="' + esc(entry.image) + '" alt="' + esc(entry.title) + '" />' +
      '<h2 id="detailTitle" style="margin:0 0 5px">' + esc(entry.title) + "</h2>" +
      '<p class="muted" style="margin:0 0 12px">' + esc(entry.access) + " • " + esc(entry.badge) + "</p>" +
      '<p style="line-height:1.56;margin:0 0 18px">' + esc(entry.description) + "</p>" +
      '<a class="btn btn-primary" id="launchLink" href="' + esc(url) + '" target="_blank" rel="noopener noreferrer">Iniciar Oficial ↗</a> ' +
      '<button class="btn btn-ghost" data-close-modal="detailModal">Voltar</button>';
    document.getElementById("launchLink").addEventListener("click", function () { recordRecent(entry.id); });
    document.getElementById("detailModal").classList.remove("hidden");
  }

  function render() {
    if (state.activeTab === "inicio") renderInicio();
    else if (state.activeTab === "controle") renderControle();
    else if (state.activeTab === "config") renderConfig();
    else renderSection(state.activeTab);

    toArray(mainEl.querySelectorAll("[data-fav-id]")).forEach(function (b) {
      b.addEventListener("click", function (ev) {
        ev.stopPropagation();
        toggleFav(b.getAttribute("data-fav-id"));
        render();
      });
    });
    toArray(mainEl.querySelectorAll("[data-entry-id]")).forEach(function (c) {
      c.addEventListener("click", function () { openDetail(c.getAttribute("data-entry-id")); });
      c.addEventListener("keydown", function (ev) {
        if (ev.key === "Enter" || ev.key === " ") { ev.preventDefault(); openDetail(c.getAttribute("data-entry-id")); }
      });
    });
  }

  function pollGamepad() {
    if (navigator.getGamepads) {
      var pads = navigator.getGamepads();
      var pad = null;
      for (var i = 0; i < pads.length; i++) if (pads[i] && pads[i].connected) { pad = pads[i]; break; }
      if (pad) {
        if (state.activeTab === "controle") {
          var ps = document.getElementById("padStatus");
          if (ps) ps.textContent = "Conectado: " + pad.id;
          for (var b = 0; b < BUTTON_NAMES.length; b++) {
            var el = document.getElementById("padBtn_" + b);
            if (el) el.className = (pad.buttons[b] && pad.buttons[b].pressed) ? "pad-key pressed" : "pad-key";
          }
          if (pad.axes && pad.axes.length >= 4) {
            drawStick("stickL", pad.axes[0], pad.axes[1]);
            drawStick("stickR", pad.axes[2], pad.axes[3]);
          }
          var ltv = Math.round(((pad.buttons[6] && pad.buttons[6].value) || 0) * 100);
          var rtv = Math.round(((pad.buttons[7] && pad.buttons[7].value) || 0) * 100);
          var ltEl = document.getElementById("ltVal"), rtEl = document.getElementById("rtVal");
          if (ltEl) { ltEl.textContent = ltv + "%"; document.getElementById("ltBar").style.width = ltv + "%"; }
          if (rtEl) { rtEl.textContent = rtv + "%"; document.getElementById("rtBar").style.width = rtv + "%"; }
        }
        var now = (window.performance && performance.now) ? performance.now() : Date.now();
        if (now - state.lastPadPress > 200) {
          var l1 = pad.buttons[4] && pad.buttons[4].pressed;
          var r1 = pad.buttons[5] && pad.buttons[5].pressed;
          var left = (pad.buttons[14] && pad.buttons[14].pressed) || (pad.axes && pad.axes[0] < -0.6);
          var right = (pad.buttons[15] && pad.buttons[15].pressed) || (pad.axes && pad.axes[0] > 0.6);
          var confirmBtn = state.settings.swapAB ? 1 : 0;
          var backBtn = state.settings.swapAB ? 0 : 1;
          if (l1 || r1) {
            var idx = TAB_ORDER.indexOf(state.activeTab);
            setTab(TAB_ORDER[(idx + (r1 ? 1 : -1) + TAB_ORDER.length) % TAB_ORDER.length]);
            state.lastPadPress = now;
          } else if (left || right) {
            var cards = toArray(mainEl.querySelectorAll(".card"));
            if (cards.length) {
              cards.forEach(function (c) { c.classList.remove("pad-focus"); });
              state.padFocusIdx = (state.padFocusIdx + (right ? 1 : -1) + cards.length) % cards.length;
              cards[state.padFocusIdx].classList.add("pad-focus");
              cards[state.padFocusIdx].focus();
            }
            state.lastPadPress = now;
          } else if (pad.buttons[confirmBtn] && pad.buttons[confirmBtn].pressed) {
            var list = toArray(mainEl.querySelectorAll(".card"));
            if (list[state.padFocusIdx]) list[state.padFocusIdx].click();
            state.lastPadPress = now;
          } else if (pad.buttons[backBtn] && pad.buttons[backBtn].pressed) {
            document.getElementById("detailModal").classList.add("hidden");
            state.lastPadPress = now;
          }
        }
      }
    }
    if (window.requestAnimationFrame) requestAnimationFrame(pollGamepad);
    else setTimeout(pollGamepad, 120);
  }

  document.addEventListener("click", function (e) {
    var t = e.target;
    while (t && t !== document) {
      if (t.getAttribute && t.getAttribute("data-close-modal")) {
        document.getElementById(t.getAttribute("data-close-modal")).classList.add("hidden");
        return;
      }
      t = t.parentNode;
    }
  });
  toArray(document.querySelectorAll(".nav-tab")).forEach(function (b) {
    b.addEventListener("click", function () { setTab(b.getAttribute("data-tab")); });
  });
  document.getElementById("brandHome").addEventListener("click", function () { setTab("inicio"); });
  document.getElementById("fullscreenBtn").addEventListener("click", toggleFullscreen);
  searchInput.addEventListener("input", function (e) {
    state.search = e.target.value;
    if (state.activeTab !== "controle" && state.activeTab !== "config") render();
  });
  document.addEventListener("keydown", function (e) {
    if (e.key === "Escape") document.getElementById("detailModal").classList.add("hidden");
    else if ((e.key === "f" || e.key === "F") && (!e.target || e.target.tagName.toLowerCase() !== "input")) toggleFullscreen();
  });

  function boot() {
    try {
      var saved = localStorage.getItem("xcloudps5_cfg");
      if (saved) {
        var parsed = JSON.parse(saved);
        for (var k in parsed) if (Object.prototype.hasOwnProperty.call(parsed, k)) state.settings[k] = parsed[k];
      }
    } catch (e) {}

    httpReq("GET", "/api/settings", null, function (err, s) {
      if (!err && s && typeof s === "object") {
        for (var k in s) if (Object.prototype.hasOwnProperty.call(s, k)) state.settings[k] = s[k];
        regionPillEl.textContent = String(state.settings.region || "auto").toUpperCase();
      }
    });
    httpReq("GET", "/api/health", null, function (err, h) {
      if (!err && h) {
        modePillEl.textContent = h.ps5Mode ? "PS5 v" + h.version : "v" + h.version;
        statusTextEl.textContent = "xcloudps5 v" + h.version + " • " + h.embeddedAssets + " assets embutidos • GR33N / Better xCloud Edition";
      }
    });
    httpReq("GET", "/api/catalog", null, function (err, cat) {
      if (!err && cat) state.catalog = cat;
      render();
    });
    measurePing();
    setInterval(measurePing, 4000);
    pollGamepad();
  }

  boot();
})();
