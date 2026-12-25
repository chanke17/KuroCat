/* KuroCat self-hosted download center behaviour:
   - Auto-detects visitor OS (or honors ?os=mac|win|linux query parameter)
   - Highlights recommended platform card & populates hero quick-download card
   - Hydrates live release metadata from /download/download-manifest.json (graceful SSR fallback)
   - Handles x86_64 / ARM64 tabs, OS filter, and one-click SHA-256 / install command copy */
(function () {
  'use strict';

  var T = window.KURO_DL_I18N || {};
  var $ = function (sel, el) { return (el || document).querySelector(sel); };
  var $$ = function (sel, el) { return Array.prototype.slice.call((el || document).querySelectorAll(sel)); };

  function fmtKB(bytes) {
    if (typeof bytes !== 'number' || !isFinite(bytes)) return '';
    return Math.floor(bytes / 1024 + 0.5) + ' KB';
  }

  /* ---------- Toast ---------- */
  var toastEl = $('#toast');
  var toastTimer = 0;
  function toast(msg) {
    if (!toastEl || !msg) return;
    toastEl.textContent = msg;
    toastEl.classList.add('show');
    clearTimeout(toastTimer);
    toastTimer = setTimeout(function () { toastEl.classList.remove('show'); }, 1900);
  }

  /* ---------- OS & Arch detection ---------- */
  function queryOS() {
    try {
      var params = new URLSearchParams(window.location.search);
      var q = (params.get('os') || '').toLowerCase();
      if (q === 'mac' || q === 'macos') return 'mac';
      if (q === 'win' || q === 'windows') return 'win';
      if (q === 'linux' || q === 'uos') return 'linux';
    } catch (e) { /* ignore */ }
    return null;
  }
  function detectOS() {
    var fromQuery = queryOS();
    if (fromQuery) return fromQuery;
    var p = ((navigator.userAgentData && navigator.userAgentData.platform) || navigator.platform || '').toLowerCase();
    var ua = (navigator.userAgent || '').toLowerCase();
    if (/iphone|ipad|ipod|android/.test(ua)) return null;
    if (p.indexOf('mac') > -1 || /mac os x/.test(ua)) return 'mac';
    if (p.indexOf('win') > -1 || /windows/.test(ua)) return 'win';
    if (p.indexOf('linux') > -1 || /linux|x11|cros/.test(ua)) return 'linux';
    return null;
  }
  function isArm64() {
    return /aarch64|arm64|armv8/i.test(navigator.userAgent || '');
  }

  var detectedOS = detectOS();
  var arm = isArm64();

  function applyDetectedHighlight(os) {
    $$('.dl-col').forEach(function (col) {
      col.classList.toggle('is-detected', !!os && col.getAttribute('data-os') === os);
    });
  }

  function updateRecCard(os, manifest) {
    if (!os) return;
    var kicker = $('#recKicker');
    var title = $('#recTitle');
    var desc = $('#recDesc');
    var fileWrap = $('#recFile');
    var fileName = $('#recFileName');
    var fileSize = $('#recFileSize');
    var primary = $('#recPrimary');
    var primaryLabel = $('#recPrimaryLabel');
    var backup = $('#recBackup');
    if (!primary || !title) return;

    var assetKey = os === 'mac' ? 'mac' : os === 'win' ? 'win' : (arm ? 'linDebArm' : 'linDebAmd');
    var meta = manifest && manifest.assets && manifest.assets[assetKey];
    var originHref = meta ? meta.originUrl : ($('[data-asset-origin="' + assetKey + '"]') || {}).getAttribute && $('[data-asset-origin="' + assetKey + '"]').getAttribute('href');
    var ghHref = meta ? meta.githubUrl : ($('[data-asset-gh="' + assetKey + '"]') || {}).getAttribute && $('[data-asset-gh="' + assetKey + '"]').getAttribute('href');
    var fname = meta ? meta.file : ($('[data-asset-file="' + assetKey + '"]') || {}).textContent;
    var fsize = meta ? fmtKB(meta.bytes) : ($('[data-asset-size="' + assetKey + '"]') || {}).textContent;
    if (!fname && os === 'linux') fname = arm ? 'KuroCat-Linux-arm64.deb' : 'KuroCat-Linux-amd64.deb';

    if (kicker && T.rec_kicker) kicker.textContent = T.rec_kicker;
    if (T['os_title_' + os]) title.textContent = T['os_title_' + os];
    if (desc && T['os_desc_' + os]) desc.textContent = T['os_desc_' + os];
    if (fileWrap && fileName && fileSize && fname) {
      fileName.textContent = fname;
      fileSize.textContent = fsize || '';
      fileWrap.hidden = false;
    }
    if (originHref) {
      primary.setAttribute('href', originHref);
      primary.setAttribute('download', '');
    }
    if (primaryLabel && T.dl_for && T['os_short_' + os]) {
      primaryLabel.textContent = T.dl_for.replace('{os}', T['os_short_' + os]);
    }
    if (backup && ghHref) backup.setAttribute('href', ghHref);
  }

  applyDetectedHighlight(detectedOS);
  updateRecCard(detectedOS, null);

  /* ---------- Linux Arch Tabs ---------- */
  $$('.arch').forEach(function (group) {
    var colEl = group.closest('.dl-col');
    group.addEventListener('click', function (e) {
      var btn = e.target.closest('button[data-arch]');
      if (!btn) return;
      var arch = btn.getAttribute('data-arch');
      $$('button[data-arch]', group).forEach(function (b) { b.setAttribute('aria-selected', b === btn ? 'true' : 'false'); });
      $$('[data-arch-panel]', colEl).forEach(function (p) { p.hidden = p.getAttribute('data-arch-panel') !== arch; });
    });
  });
  if (arm) {
    var armBtn = $('button[data-arch="arm"]');
    if (armBtn) armBtn.click();
  }

  /* ---------- OS Filter Tabs ---------- */
  var filterGroup = $('.os-filter');
  var grid = $('#dlGrid');
  if (filterGroup && grid) {
    filterGroup.addEventListener('click', function (e) {
      var btn = e.target.closest('button[data-os-filter]');
      if (!btn) return;
      var target = btn.getAttribute('data-os-filter');
      $$('button[data-os-filter]', filterGroup).forEach(function (b) { b.setAttribute('aria-selected', b === btn ? 'true' : 'false'); });
      $$('.dl-col', grid).forEach(function (col) {
        col.hidden = target !== 'all' && col.getAttribute('data-os') !== target;
      });
      grid.classList.toggle('is-single', target !== 'all');
    });
  }

  /* ---------- Manifest hydration (keeps page live if only download-manifest.json is updated) ---------- */
  function hydrateManifest(m) {
    if (!m || !m.assets) return;
    if (m.tag) $$('[data-manifest-tag]').forEach(function (el) { el.textContent = m.tag; });
    if (m.date) $$('[data-manifest-date]').forEach(function (el) { el.textContent = m.date; });
    Object.keys(m.assets).forEach(function (k) {
      var a = m.assets[k];
      if (!a) return;
      if (a.file) $$('[data-asset-file="' + k + '"]').forEach(function (el) { el.textContent = a.file; });
      if (typeof a.bytes === 'number') $$('[data-asset-size="' + k + '"]').forEach(function (el) { el.textContent = fmtKB(a.bytes); });
      if (a.originUrl) $$('[data-asset-origin="' + k + '"]').forEach(function (el) { el.setAttribute('href', a.originUrl); });
      if (a.githubUrl) $$('[data-asset-gh="' + k + '"]').forEach(function (el) { el.setAttribute('href', a.githubUrl); });
      if (a.sha256) {
        $$('[data-asset-sha="' + k + '"]').forEach(function (el) { el.textContent = a.sha256; });
        $$('[data-copy-asset="' + k + '"]').forEach(function (el) { el.setAttribute('data-copy', a.sha256); });
      }
    });
    updateRecCard(detectedOS, m);
  }
  if (window.fetch) {
    fetch('/download/download-manifest.json', { cache: 'no-cache' })
      .then(function (r) { return r.ok ? r.json() : null; })
      .then(function (m) { if (m) hydrateManifest(m); })
      .catch(function () { /* keep SSR DOM */ });
  }

  /* ---------- Copy SHA-256 & commands ---------- */
  function copyText(text) {
    if (navigator.clipboard && window.isSecureContext) return navigator.clipboard.writeText(text);
    return new Promise(function (resolve, reject) {
      var ta = document.createElement('textarea');
      ta.value = text; ta.setAttribute('readonly', ''); ta.style.position = 'fixed'; ta.style.opacity = '0';
      document.body.appendChild(ta); ta.select();
      var ok = false;
      try { ok = document.execCommand('copy'); } catch (err) { ok = false; }
      document.body.removeChild(ta);
      if (ok) resolve(); else reject(new Error('copy failed'));
    });
  }
  document.addEventListener('click', function (e) {
    var btn = e.target.closest('.copy[data-copy]');
    if (!btn) return;
    var kind = btn.getAttribute('data-copy-kind');
    copyText(btn.getAttribute('data-copy')).then(function () {
      btn.classList.add('done');
      setTimeout(function () { btn.classList.remove('done'); }, 1600);
      toast(kind === 'cmd' ? (T.cmd_copied || 'Copied') : (T.copied || 'Copied'));
    }, function () {
      toast(T.copy_fail || 'Copy failed');
    });
  });

  /* ---------- Reward dialog & gentle post-download thanks strip ---------- */
  var rewardDlg = $('#rewardDialog');
  $$('[data-open-reward]').forEach(function (button) {
    button.addEventListener('click', function () {
      if (rewardDlg && typeof rewardDlg.showModal === 'function') rewardDlg.showModal();
      else window.open('/assets/kurocat_reward.png', '_blank', 'noopener');
    });
  });
  if (rewardDlg) {
    var closeRewardBtn = $('#closeRewardBtn');
    if (closeRewardBtn) closeRewardBtn.addEventListener('click', function () { rewardDlg.close(); });
    rewardDlg.addEventListener('click', function (e) { if (e.target === rewardDlg) rewardDlg.close(); });
  }

  var thanksBar = $('#dlThanks');
  var supportCard = $('#support');
  var dismissLaunchBtn = $('#dismissLaunchBar');
  if (dismissLaunchBtn) {
    dismissLaunchBtn.addEventListener('click', function () {
      document.documentElement.classList.add('launch-dismissed');
      try { sessionStorage.setItem('kuro-potepup-dismissed', '1'); } catch (e) {}
    });
  }
  var closeThanksBtn = $('#closeDlThanks');
  if (closeThanksBtn && thanksBar) {
    closeThanksBtn.addEventListener('click', function () { thanksBar.hidden = true; });
  }
  document.addEventListener('click', function (e) {
    var link = e.target.closest('a[data-asset-origin], a[data-asset-gh], #recPrimary');
    if (!link) return;
    var href = link.getAttribute('href') || '';
    if (!href || href.charAt(0) === '#') return;
    if (thanksBar) thanksBar.hidden = false;
    if (supportCard) {
      supportCard.classList.add('is-highlighted');
      setTimeout(function () { supportCard.classList.remove('is-highlighted'); }, 4000);
    }
    if (T.dl_started) toast(T.dl_started);
  });
})();
