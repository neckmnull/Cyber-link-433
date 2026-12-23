/* Standalone UI demo. No device, radio, identity or delivery API is connected. */
(() => {
  'use strict';

  const $ = (selector, root = document) => root.querySelector(selector);
  const $$ = (selector, root = document) => [...root.querySelectorAll(selector)];
  const views = ['chats', 'network', 'device', 'settings'];
  const backdrop = $('#dialogBackdrop');
  const dialogBody = $('#dialogBody');
  const confirmButton = $('#dialogConfirm');
  let activeFilter = 'all';
  let activeConversation = $('.conversation-item.is-selected');
  const conversationMessages = new Map();
  let previousFocus = null;
  let snackbarTimer;

  // The following markup is local static UI copy, never user-supplied HTML.
  const dialogs = {
    message: {
      title: 'New message',
      body: '<div class="field"><label for="recipient">Recipient</label><input id="recipient" placeholder="Name or node ID" autocomplete="off"></div><div class="field"><label for="draft">Message</label><textarea id="draft" rows="3" placeholder="Write a demo draft…"></textarea></div><p>Saved only in this browser session. Not sent or delivered.</p>',
      action: 'Create demo draft'
    },
    group: {
      title: 'Create group',
      body: '<div class="field"><label for="groupName">Group name</label><input id="groupName" placeholder="Name your group"></div><p>Membership and group keys require verified identities. This preview does not create a real group.</p>',
      action: 'Preview demo group'
    },
    filters: { title: 'Conversation filters', body: '<p>Use the chips above the conversation list to view all, unread, queued, failed or archived demo conversations.</p>', action: 'Got it' },
    details: { title: 'Conversation details', body: '<p><strong>Trust:</strong> Unverified<br><strong>Session:</strong> Demo / unavailable</p><p>No secure session is established. Message status needs a Device API event.</p>', action: 'Close' },
    diagnostics: { title: 'Run diagnostics', body: '<p><strong>Unavailable.</strong> No Device API or live radio test is connected.</p>', action: 'Acknowledge' },
    selftest: { title: 'Device self-test', body: '<p>This API command is planned. No hardware will be touched.</p>', action: 'Acknowledge' },
    transport: { title: 'Temporary UI transport', body: '<p>A real transport needs an explicit timer and backend event. This mockup does not connect.</p>', action: 'Acknowledge' },
    preview: { title: 'Preview settings', body: '<p>Appearance and notifications on this page are local demo preferences only.</p><p>No device configuration will change.</p>', action: 'Close' },
    firmware: { title: 'Firmware & updates', body: '<p>Signature verification, staging, rollback and downgrade protection are planned. No firmware is downloaded.</p>', action: 'Close' },
    planned: { title: 'Capability unavailable', body: '<p><strong>Planned / unavailable.</strong> Documented for the target product, not implemented in this prototype.</p>', action: 'Understood' },
    danger: { title: 'Danger  ', body: '<p><strong>Nothing will be deleted.</strong></p><p>Wipe, revoke and reset require explicit backend commands and evidence-backed results. They remain unavailable.</p>', action: 'Close' },
    about: { title: 'About this mockup', body: '<p>StealthMesh Material 3-inspired UI demonstrator with local demo interactions.</p><p>This is not a secure connection. No firmware, radio or Device API is connected.</p>', action: 'Close' }
  };

  function notify(message) {
    const host = $('#snackbarHost');
    host.replaceChildren();
    const snackbar = document.createElement('div');
    snackbar.className = 'snackbar';
    snackbar.setAttribute('role', 'status');
    snackbar.textContent = message;
    host.append(snackbar);
    clearTimeout(snackbarTimer);
    snackbarTimer = setTimeout(() => snackbar.remove(), 4000);
  }

  function showView(name, updateHash = true) {
    if (!views.includes(name)) return;
    $$('.view').forEach(section => {
      const selected = section.id === `view-${name}`;
      section.hidden = !selected;
      section.classList.toggle('is-active', selected);
    });
    $$('[data-view]').forEach(button => {
      if (button.dataset.view === name) button.setAttribute('aria-current', 'page');
      else button.removeAttribute('aria-current');
    });
    $('#pageTitle').textContent = $(`#view-${name}`).dataset.title;
    $('.fab').classList.toggle('is-visible', name === 'chats');
    if (updateHash && location.hash !== `#${name}`) history.pushState(null, '', `#${name}`);
    window.scrollTo({ top: 0, behavior: 'instant' });
  }

  function showDialog(key) {
    const data = dialogs[key] || dialogs.planned;
    if (!backdrop.hidden) return;
    previousFocus = document.activeElement;
    $('#dialogTitle').textContent = data.title;
    dialogBody.innerHTML = data.body;
    confirmButton.textContent = data.action;
    confirmButton.dataset.action = key;
    backdrop.hidden = false;
    document.body.classList.add('has-dialog');
    $('.app-shell').inert = true;
    $('.bottom-nav').inert = true;
    $('.fab').inert = true;
    // Prevent focus from escaping to the underlying page, including Shift+Tab.
    $('.dialog-close').focus();
  }

  function closeDialog() {
    if (backdrop.hidden) return;
    backdrop.hidden = true;
    document.body.classList.remove('has-dialog');
    $('.app-shell').inert = false;
    $('.bottom-nav').inert = false;
    $('.fab').inert = false;
    dialogBody.replaceChildren();
    if (previousFocus && previousFocus.isConnected && !previousFocus.closest('[hidden]')) previousFocus.focus();
    previousFocus = null;
  }

  function applyFilter() {
    const query = $('#conversationSearch').value.trim().toLocaleLowerCase();
    let visible = 0;
    $$('.conversation-item').forEach(item => {
      const matchesFilter = activeFilter === 'all' || item.dataset.kind.split(' ').includes(activeFilter);
      const matchesQuery = item.textContent.toLocaleLowerCase().includes(query);
      item.hidden = !(matchesFilter && matchesQuery);
      if (!item.hidden) visible++;
    });
    $('#conversationEmpty').hidden = visible > 0;
  }

  function selectConversation(item) {
    if (activeConversation && activeConversation !== item) {
      conversationMessages.set(activeConversation, $('#messages').cloneNode(true));
    }
    activeConversation = item;
    $$('.conversation-item').forEach(button => {
      const selected = button === item;
      button.classList.toggle('is-selected', selected);
      button.setAttribute('aria-pressed', String(selected));
    });
    $('#chatTitle').textContent = $('strong', item).textContent;
    $('#chatState').textContent = item.dataset.kind.includes('failed')
      ? 'Route unavailable · Failed demo state'
      : item.dataset.kind.includes('draft') ? 'Local demo draft · not transmitted' : 'Demo conversation · event-dependent status';
    if (conversationMessages.has(item)) {
      $('#messages').replaceChildren(...[...conversationMessages.get(item).children].map(node => node.cloneNode(true)));
    } else {
      const event = document.createElement('div');
      event.className = 'message-event';
      event.textContent = 'No message history is available for this demo conversation.';
      $('#messages').replaceChildren(event);
    }
    notify('Demo conversation opened');
  }

  function addMessage(text) {
    const bubble = document.createElement('div');
    bubble.className = 'message message-out';
    const content = document.createElement('p');
    content.textContent = text;
    const status = document.createElement('small');
    status.textContent = 'Now · Stored locally · Demo';
    bubble.append(content, status);
    $('#messages').append(bubble);
    bubble.scrollIntoView({ block: 'nearest', behavior: 'smooth' });
    notify('Added to this browser session. Delivery is not confirmed.');
  }

  function createDemoConversation(recipient, draft) {
    if (activeConversation) conversationMessages.set(activeConversation, $('#messages').cloneNode(true));
    const item = document.createElement('button');
    item.className = 'conversation-item';
    item.type = 'button';
    item.dataset.kind = 'draft';
    item.setAttribute('aria-pressed', 'false');
    const avatar = document.createElement('span');
    avatar.className = 'avatar avatar-alt';
    avatar.textContent = recipient.slice(0, 2).toLocaleUpperCase();
    const copy = document.createElement('span');
    copy.className = 'item-copy';
    const title = document.createElement('strong');
    title.textContent = recipient;
    const preview = document.createElement('span');
    preview.textContent = draft;
    copy.append(title, preview);
    const badge = document.createElement('span');
    badge.className = 'status-badge status-demo';
    badge.textContent = 'Draft';
    item.append(avatar, copy, badge);
    $('#conversationList').prepend(item);
    activeConversation = item;
    $('#chatTitle').textContent = recipient;
    $('#chatState').textContent = 'Local demo draft · not transmitted';
    $$('.conversation-item').forEach(button => {
      const selected = button === item;
      button.classList.toggle('is-selected', selected);
      button.setAttribute('aria-pressed', String(selected));
    });
    $('#messages').replaceChildren();
    $('.filter-chip[data-filter="all"] span').textContent = String($$('.conversation-item').length);
    activeFilter = 'all';
    $$('[data-filter]').forEach(button => {
      const selected = button.dataset.filter === 'all';
      button.classList.toggle('is-selected', selected);
      button.setAttribute('aria-pressed', String(selected));
    });
    $('#conversationSearch').value = '';
    applyFilter();
    addMessage(draft);
  }

  function updateTheme(dark) {
    document.documentElement.dataset.theme = dark ? 'dark' : 'light';
    const themeSwitch = $('#darkThemeSwitch');
    themeSwitch.classList.toggle('is-on', dark);
    themeSwitch.setAttribute('aria-pressed', String(dark));
    $('#themeToggle').setAttribute('aria-label', dark ? 'Use light theme' : 'Use dark theme');
    $('#themeToggle').setAttribute('aria-pressed', String(dark));
    $('#themeIcon').setAttribute('href', dark ? '#i-sun' : '#i-moon');
    $('meta[name="theme-color"]').content = dark ? '#141318' : '#f9f7ff';
    try { localStorage.setItem('sm-theme', dark ? 'dark' : 'light'); } catch { /* Private browsing may block storage. */ }
  }

  document.addEventListener('click', event => {
    const navigation = event.target.closest('[data-view]');
    if (navigation) { showView(navigation.dataset.view); return; }
    const modalTrigger = event.target.closest('[data-modal]');
    if (modalTrigger) { showDialog(modalTrigger.dataset.modal); return; }
    const filter = event.target.closest('[data-filter]');
    if (filter) {
      activeFilter = filter.dataset.filter;
      $$('[data-filter]').forEach(button => {
        const active = button === filter;
        button.classList.toggle('is-selected', active);
        button.setAttribute('aria-pressed', String(active));
      });
      applyFilter();
      return;
    }
    const conversation = event.target.closest('.conversation-item');
    if (conversation) selectConversation(conversation);
  });

  $('#conversationSearch').addEventListener('input', applyFilter);
  $('#composer').addEventListener('submit', event => {
    event.preventDefault();
    const input = $('#messageInput');
    const text = input.value.trim();
    if (!text) { input.focus(); return; }
    addMessage(text);
    input.value = '';
    input.focus();
  });
  $('#messageInput').addEventListener('keydown', event => {
    if (event.key === 'Enter' && !event.shiftKey && !event.isComposing) {
      event.preventDefault();
      $('#composer').requestSubmit();
    }
  });

  $('#themeToggle').addEventListener('click', () => updateTheme(document.documentElement.dataset.theme !== 'dark'));
  $('#darkThemeSwitch').addEventListener('click', () => updateTheme(document.documentElement.dataset.theme !== 'dark'));
  $$('[data-switch]').forEach(button => button.addEventListener('click', () => {
    const enabled = button.classList.toggle('is-on');
    button.setAttribute('aria-pressed', String(enabled));
    if (button.getAttribute('aria-label') === 'Toggle dynamic color') {
      document.documentElement.dataset.accent = enabled ? 'expressive' : 'neutral';
      notify(enabled ? 'Expressive accent restored.' : 'Neutral accent applied to this page.');
    } else if (button.getAttribute('aria-label') === 'Toggle reduced motion') {
      document.documentElement.dataset.reducedMotion = String(enabled);
      notify(enabled ? 'Reduced motion enabled for this page.' : 'System motion preference restored.');
    } else {
      $$('.conversation-item').forEach(item => {
        if (item.dataset.kind.includes('unread')) $('.status-badge', item).hidden = !enabled;
      });
      notify('Unread indicators updated for this page. No device setting was changed.');
    }
  }));

  $('#dismissNotice').addEventListener('click', () => $('#demoNotice').remove());
  $('#refreshNetwork').addEventListener('click', () => notify('Local demo snapshot shown. No device was queried.'));
  $('#dialogCancel').addEventListener('click', closeDialog);
  $('.dialog-close').addEventListener('click', closeDialog);
  backdrop.addEventListener('click', event => { if (event.target === backdrop) closeDialog(); });
  confirmButton.addEventListener('click', () => {
    const action = confirmButton.dataset.action;
    if (action === 'message') {
      const recipient = $('#recipient').value.trim();
      const draft = $('#draft').value.trim();
      if (!recipient) { $('#recipient').focus(); notify('Enter a recipient for the demo draft.'); return; }
      if (!draft) { $('#draft').focus(); notify('Write a message for the demo draft.'); return; }
      closeDialog();
      showView('chats');
      createDemoConversation(recipient, draft);
      return;
    }
    if (action === 'group') {
      if (!$('#groupName').value.trim()) { $('#groupName').focus(); notify('Enter a name for the demo group.'); return; }
      closeDialog();
      notify('Demo group preview only. No group, members or keys were created.');
      return;
    }
    closeDialog();
    if (action === 'danger') notify('Destructive actions remain unavailable. No data was deleted.');
  });

  document.addEventListener('keydown', event => {
    if (backdrop.hidden) return;
    if (event.key === 'Escape') { event.preventDefault(); closeDialog(); return; }
    if (event.key !== 'Tab') return;
    const focusables = $$('button:not([disabled]), input:not([disabled]), textarea:not([disabled]), a[href]', $('.dialog')).filter(el => el.getClientRects().length);
    if (!focusables.length) { event.preventDefault(); return; }
    const first = focusables[0];
    const last = focusables[focusables.length - 1];
    if (event.shiftKey && document.activeElement === first) { event.preventDefault(); last.focus(); }
    else if (!event.shiftKey && document.activeElement === last) { event.preventDefault(); first.focus(); }
  });

  window.addEventListener('hashchange', () => showView(views.includes(location.hash.slice(1)) ? location.hash.slice(1) : 'chats', false));
  window.addEventListener('popstate', () => showView(views.includes(location.hash.slice(1)) ? location.hash.slice(1) : 'chats', false));
  $('.brand').addEventListener('click', event => { event.preventDefault(); showView('chats'); });
  try { updateTheme(localStorage.getItem('sm-theme') === 'dark'); } catch { updateTheme(false); }
  showView(views.includes(location.hash.slice(1)) ? location.hash.slice(1) : 'chats', false);
})();