(() => {
  'use strict';
  const $ = id => document.getElementById(id);
  let history = [], attachments = [], busy = false;
  let currentRequestId = null, lastUserMessage = null, lastAssistantRaw = '';
  const newRequestId = () => (window.crypto && crypto.randomUUID) ? crypto.randomUUID() : ('nppai-' + Date.now() + '-' + Math.random().toString(16).slice(2));
  let models = [], activeModel = 0, editingIndex = -1;

  const sendHost = message => {
    if (window.chrome && chrome.webview) chrome.webview.postMessage(JSON.stringify(message));
    else console.log('NppAI host message', message);
  };
  const esc = value => String(value ?? '').replace(/[&<>"']/g, c => ({
    '&':'&amp;', '<':'&lt;', '>':'&gt;', '"':'&quot;', "'":'&#39;'
  }[c]));
  function inlineMd(text) {
    let out = esc(text);
    // Inline code is protected first so emphasis markers inside it remain literal.
    const code = [];
    out = out.replace(/`([^`]+)`/g, (_, value) => {
      const token = '\u0000' + code.length + '\u0000';
      code.push('<code>' + value + '</code>');
      return token;
    });
    out = out
      .replace(/\[([^\]]+)\]\((https?:\/\/[^\s)]+)\)/g,
        '<a href="$2" target="_blank" rel="noopener noreferrer">$1</a>')
      .replace(/\*\*([^*]+)\*\*/g, '<strong>$1</strong>')
      .replace(/__([^_]+)__/g, '<strong>$1</strong>')
      .replace(/\*([^*]+)\*/g, '<em>$1</em>')
      .replace(/~~([^~]+)~~/g, '<del>$1</del>');
    return out.replace(/\u0000(\d+)\u0000/g, (_, i) => code[Number(i)]);
  }

  function mdFallback(value) {
    const lines = String(value ?? '').replace(/\r\n?/g, '\n').split('\n');
    const html = [];
    let paragraph = [], listType = '', listItems = [], quote = [], codeLines = null;

    const flushParagraph = () => {
      if (paragraph.length) {
        html.push('<p>' + paragraph.map(inlineMd).join('<br>') + '</p>');
        paragraph = [];
      }
    };
    const flushList = () => {
      if (!listItems.length) return;
      const tag = listType === 'ol' ? 'ol' : 'ul';
      html.push('<' + tag + '>' + listItems.map(x => '<li>' + inlineMd(x) + '</li>').join('') + '</' + tag + '>');
      listItems = []; listType = '';
    };
    const flushQuote = () => {
      if (quote.length) {
		html.push('<blockquote>' + mdFallback(quote.join('\n')) + '</blockquote>');
        quote = [];
      }
    };
    const codeBlock = source => {
      const encoded = btoa(unescape(encodeURIComponent(source)));
      return '<div class="code-block"><div class="code-toolbar"><span>代码</span>' +
        '<button class="copy-code" type="button" data-code="' + encoded + '">复制</button></div>' +
        '<pre><code>' + esc(source) + '</code></pre></div>';
    };

    for (const line of lines) {
      if (codeLines !== null) {
        if (/^\s*```/.test(line)) {
          html.push(codeBlock(codeLines.join('\n')));
          codeLines = null;
        } else codeLines.push(line);
        continue;
      }
      const fence = line.match(/^\s*```(?:[\w+-]+)?\s*$/);
      if (fence) {
        flushParagraph(); flushList(); flushQuote();
        codeLines = [];
        continue;
      }
      if (!line.trim()) {
        flushParagraph(); flushList(); flushQuote();
        continue;
      }
      const heading = line.match(/^(#{1,6})\s+(.+)$/);
      if (heading) {
        flushParagraph(); flushList(); flushQuote();
        const level = heading[1].length;
        html.push('<h' + level + '>' + inlineMd(heading[2]) + '</h' + level + '>');
        continue;
      }
      if (/^\s*(---+|___+|\*\*\*+)\s*$/.test(line)) {
        flushParagraph(); flushList(); flushQuote();
        html.push('<hr>');
        continue;
      }
      const quoteLine = line.match(/^\s*>\s?(.*)$/);
      if (quoteLine) {
        flushParagraph(); flushList();
        quote.push(quoteLine[1]);
        continue;
      } else flushQuote();

      const ordered = line.match(/^\s*\d+[.)]\s+(.+)$/);
      const unordered = line.match(/^\s*[-*+]\s+(.+)$/);
      if (ordered || unordered) {
        flushParagraph();
        const nextType = ordered ? 'ol' : 'ul';
        if (listType && listType !== nextType) flushList();
        listType = nextType;
        listItems.push((ordered || unordered)[1]);
        continue;
      }
      flushList();
      paragraph.push(line);
    }
    if (codeLines !== null) html.push(codeBlock(codeLines.join('\n')));
    flushParagraph(); flushList(); flushQuote();
    return html.join('');
  }

  // --------------------------------------------------
  // Markdown 渲染器：优先使用 markdown-it
  // --------------------------------------------------
  let markdownParser = null;
  
  if (typeof window.markdownit === 'function') {
      markdownParser = window.markdownit({
          html: false,
          linkify: true,
          breaks: true,
          typographer: false
      });
  
      // 自定义代码块：保留原来的复制按钮和样式
      markdownParser.renderer.rules.fence = function(tokens, idx) {
          const token = tokens[idx];
          const source = token.content;
          const lang = (token.info || '').trim().split(/\s+/)[0] || '代码';
  
          const encoded = btoa(unescape(encodeURIComponent(source)));
  
          return '<div class="code-block">' +
              '<div class="code-toolbar">' +
              '<span>' + esc(lang) + '</span>' +
              '<button class="copy-code" type="button" data-code="' +
              encoded + '">复制</button>' +
              '</div>' +
              '<pre><code>' + markdownParser.utils.escapeHtml(source) +
              '</code></pre></div>';
      };
  
      console.log('[NppAI] markdown-it initialized');
  } else {
      console.error('[NppAI] markdown-it not loaded, using fallback');
  }
  
  // 统一 Markdown 入口
  function md(value) {
      const source = String(value ?? '');
  
      return markdownParser
          ? markdownParser.render(source)
          : mdFallback(source);
  }


  function add(role, text) {
      const box = document.createElement('div');
      box.className = 'message';
  
      // 消息角色
      const label = document.createElement('div');
      label.className = 'role';
      label.textContent = role === 'user' ? '你' : 'NppAI';
  
      // 消息正文容器
      const bubble = document.createElement('div');
      bubble.className = 'bubble';
  
      if (role === 'assistant') {
          bubble.innerHTML = md(text);
      } else {
          bubble.textContent = text;
          bubble.style.whiteSpace = 'pre-wrap';
      }
  
      box.appendChild(label);
      box.appendChild(bubble);
      if (role === 'assistant') {
        const tools = document.createElement('div');
        tools.className = 'message-tools';
        tools.innerHTML = '<button type="button" class="copy-answer">复制全文</button><button type="button" class="regenerate-answer">重新生成</button>';
        box.appendChild(tools);
      }
  
      $('messages').appendChild(box);
      $('messages').scrollTop = $('messages').scrollHeight;
  
      return bubble;
  }

  function redrawAttachments() {
    $('attachments').innerHTML = attachments.map((a,i) =>
      '<span class="attachment">' + esc(a.label) + ' <a href="#" data-i="' + i + '">×</a></span>').join('');
    $('attachments').querySelectorAll('a').forEach(a => a.onclick = e => {
      e.preventDefault(); attachments.splice(Number(a.dataset.i),1); redrawAttachments();
    });
  }
  function beginRequest(userText, displayText, addUser) {
    if (busy) return;
    if (addUser) {
      history.push({role:'user', content:userText});
      add('user', displayText);
      lastUserMessage = userText;
    }
    const bubble = add('assistant','');
    window.__nppaiCurrent = bubble;
    currentRequestId = newRequestId();
    bubble.dataset.requestId = currentRequestId;
    busy = true;
    $('send').disabled = true;
    $('stop').disabled = false;
    $('status').textContent = '正在生成...';
    sendHost({type:'send', requestId:currentRequestId, messages:history});
  }
  function doSend() {
    const question = $('prompt').value.trim();
    if (!question || busy) return;
    const context = attachments.map(a => '[Context: ' + a.label + ']\n' + a.content).join('\n\n');
    const userText = (context ? context + '\n\n' : '') + question;
    const displayText = question + (attachments.length ? '\n\n已附加 ' + attachments.length + ' 项上下文' : '');
    attachments = []; redrawAttachments(); $('prompt').value = ''; autoGrowPrompt();
    beginRequest(userText, displayText, true);
  }
  function regenerate() {
    if (busy || !lastUserMessage) return;
    // Remove the previous assistant turn from the conversation before retrying.
    while (history.length && history[history.length - 1].role === 'assistant') history.pop();
    const old = $('messages').querySelectorAll('.message');
    if (old.length) {
      const last = old[old.length - 1];
      if (last.querySelector('.role')?.textContent === 'NppAI') last.remove();
    }
    beginRequest(lastUserMessage, '重新生成上一条回答', false);
  }
  function autoGrowPrompt() {
    const el = $('prompt');
    el.style.height = 'auto';
    el.style.height = Math.min(el.scrollHeight, 180) + 'px';
  }
  function showSettings() {
    $('settingsOverlay').classList.remove('hidden');
    sendHost({type:'getModels'});
    $('settingsStatus').textContent = '正在读取模型配置...';
  }
  function hideSettings() { $('settingsOverlay').classList.add('hidden'); }
  function fillEditor(model, index) {
    editingIndex = index;
    $('cfgName').value = model?.name || '';
    $('cfgBaseUrl').value = model?.baseUrl || 'http://127.0.0.1:8000/v1';
    $('cfgApiKey').value = model?.apiKey || '';
    $('cfgModel').value = model?.model || '';
    $('cfgTemperature').value = model?.temperature ?? 0.3;
    $('cfgMaxTokens').value = model?.maxTokens ?? 8192;
    $('deleteModel').disabled = index < 0;
    $('settingsStatus').textContent = index < 0 ? '新增模型配置。' : '正在编辑：' + (model?.name || '模型');
    renderModelList();
  }
  function renderModelList() {
    $('modelList').innerHTML = models.map((m,i) =>
      '<button class="model-item ' + (i === editingIndex ? 'selected' : '') + '" data-index="' + i + '">' +
      '<span>' + esc(m.name || '未命名模型') + '</span>' +
      (i === activeModel ? '<small>默认</small>' : '') + '</button>').join('');
    $('modelList').querySelectorAll('button').forEach(button => {
      button.onclick = () => fillEditor(models[Number(button.dataset.index)], Number(button.dataset.index));
    });
  }
  function refreshModelSelect() {
    $('model').innerHTML = '';
    if (!models.length) {
      const option = document.createElement('option'); option.textContent = '未配置模型'; option.value = '-1';
      $('model').appendChild(option); return;
    }
    models.forEach((m,i) => {
      const option = document.createElement('option');
      option.value = String(i); option.textContent = m.name || ('Model ' + (i+1));
      $('model').appendChild(option);
    });
    $('model').value = String(activeModel);
  }
  function readEditor() {
    return {
      name: $('cfgName').value.trim(),
      baseUrl: $('cfgBaseUrl').value.trim(),
      apiKey: $('cfgApiKey').value,
      model: $('cfgModel').value.trim(),
      temperature: Number($('cfgTemperature').value || 0.3),
      maxTokens: Math.max(1, Math.floor(Number($('cfgMaxTokens').value || 8192)))
    };
  }
  function saveModel() {
    const model = readEditor();
    if (!model.name || !model.baseUrl || !model.model) {
      $('settingsStatus').textContent = '请填写配置名称、API Base URL 和 Model。';
      return;
    }
    if (!/^https?:\/\//i.test(model.baseUrl)) {
      $('settingsStatus').textContent = 'API Base URL 必须以 http:// 或 https:// 开头。';
      return;
    }
    if (!Number.isFinite(model.temperature) || model.temperature < 0 || model.temperature > 2) {
      $('settingsStatus').textContent = 'Temperature 必须在 0 到 2 之间。';
      return;
    }
    sendHost({type:'saveModel',index:editingIndex,model});
    $('settingsStatus').textContent = '正在保存...';
  }
  function testModel() {
    const model = readEditor();
    if (!model.baseUrl || !model.model) {
      $('settingsStatus').textContent = '请先填写 API Base URL 和 Model。'; return;
    }
    sendHost({type:'testModel',model});
    $('settingsStatus').textContent = '正在测试连接，请稍候...';
    $('testModel').disabled = true;
  }
  function deleteModel() {
    if (editingIndex < 0) return;
    if (!window.confirm('确定删除模型“' + (models[editingIndex]?.name || '') + '”吗？')) return;
    sendHost({type:'deleteModel',index:editingIndex});
    $('settingsStatus').textContent = '正在删除...';
  }

  $('messages').addEventListener('click', e => {
    const answerCopy = e.target.closest('.copy-answer');
    if (answerCopy) {
      const bubble = answerCopy.closest('.message')?.querySelector('.bubble');
      const raw = bubble?.dataset.raw || '';
      if (!raw) return;
      copyText(raw, answerCopy, '复制全文');
      return;
    }
    if (e.target.closest('.regenerate-answer')) { regenerate(); return; }
    const button = e.target.closest('.copy-code');
    if (!button) return;
    try {
      const text = decodeURIComponent(escape(atob(button.dataset.code || '')));
      if (navigator.clipboard && navigator.clipboard.writeText) {
        navigator.clipboard.writeText(text).then(() => {
          button.textContent = '已复制';
          setTimeout(() => button.textContent = '复制', 1200);
        }).catch(() => fallbackCopy(text, button));
      } else fallbackCopy(text, button);
    } catch (_) {
      button.textContent = '复制失败';
    }
  });
  function copyText(text, button, originalLabel) {
    const done = () => { button.textContent = '已复制'; setTimeout(() => button.textContent = originalLabel, 1200); };
    if (navigator.clipboard && navigator.clipboard.writeText) {
      navigator.clipboard.writeText(text).then(done).catch(() => fallbackCopy(text, button, originalLabel));
    } else fallbackCopy(text, button, originalLabel);
  }
  function fallbackCopy(text, button, originalLabel = '复制') {
    const area = document.createElement('textarea');
    area.value = text; area.style.position = 'fixed'; area.style.opacity = '0';
    document.body.appendChild(area); area.select();
    try {
      document.execCommand('copy');
      button.textContent = '已复制';
      setTimeout(() => button.textContent = originalLabel, 1200);
    } catch (_) { button.textContent = '复制失败'; }
    area.remove();
  }

  $('send').onclick = doSend;
  $('prompt').addEventListener('input', autoGrowPrompt);
  $('prompt').addEventListener('keydown', e => {
    if (e.key === 'Enter' && !e.shiftKey) { e.preventDefault(); doSend(); }
  });
  $('stop').onclick = () => { if (busy) { $('status').textContent = '正在停止...'; sendHost({type:'stop', requestId:currentRequestId}); } };
  $('selection').onclick = () => sendHost({type:'addSelection'});
  $('document').onclick = () => sendHost({type:'addDocument'});
  $('file').onclick = () => alert('文件选择器将在后续版本接入；当前可先将文件内容复制到上下文。');
  $('clear').onclick = () => { if (busy) return; history=[]; lastUserMessage=null; lastAssistantRaw=''; $('messages').innerHTML=''; };
  $('settings').onclick = showSettings;
  $('settingsClose').onclick = hideSettings;
  $('settingsOverlay').addEventListener('click', e => { if (e.target === $('settingsOverlay')) hideSettings(); });
  $('addModel').onclick = () => fillEditor(null,-1);
  $('saveModel').onclick = saveModel;
  $('testModel').onclick = testModel;
  $('deleteModel').onclick = deleteModel;
  $('model').onchange = () => {
    const index = Number($('model').value);
    if (index >= 0) sendHost({type:'setActiveModel',index});
  };

  if (window.chrome && chrome.webview) {
    chrome.webview.addEventListener('message', event => {
      const d = event.data;
      if (d.type === 'chunk') {
        if (d.requestId && d.requestId !== currentRequestId) return;
        const bubble = window.__nppaiCurrent;
        if (bubble) {
          const raw = (bubble.dataset.raw || '') + d.text;
          bubble.dataset.raw = raw; bubble.innerHTML = md(raw);
          $('messages').scrollTop = $('messages').scrollHeight;
        }
      } else if (d.type === 'done') {
        if (d.requestId && d.requestId !== currentRequestId) return;
        busy = false; $('send').disabled = false; $('stop').disabled = true;
        const bubble = window.__nppaiCurrent;
        const answer = bubble ? (bubble.dataset.raw || '') : '';
        if (d.ok && answer.trim()) {
          $('status').textContent = '完成';
          history.push({role:'assistant',content:answer});
          lastAssistantRaw = answer;
        } else {
          const reason = d.message || (answer.trim()
            ? 'AI 请求未能正常完成。'
            : '请求已结束，但没有收到 AI 回复内容。请检查 %LOCALAPPDATA%\NppAI\logs\ai-client.log。');
          $('status').textContent = d.ok ? '未收到回答' : '请求失败';
          if (bubble) {
            bubble.innerHTML = '<div class=\"response-warning\">' + esc(reason) + '</div>';
            bubble.dataset.raw = '';
          }
        }
        window.__nppaiCurrent = null;
        currentRequestId = null;
      } else if (d.type === 'context') {
        attachments.push({label:d.label,content:d.content}); redrawAttachments();
      } else if (d.type === 'models') {
        models = d.items || []; activeModel = Number(d.active || 0);
        refreshModelSelect(); renderModelList();
        $('configPath').textContent = d.configPath || '';
        if (editingIndex >= 0 && editingIndex < models.length) fillEditor(models[editingIndex],editingIndex);
        else if (models.length) fillEditor(models[Math.min(activeModel,models.length-1)],Math.min(activeModel,models.length-1));
        else fillEditor(null,-1);
      } else if (d.type === 'modelSaved' || d.type === 'modelDeleted') {
        $('settingsStatus').textContent = d.message || (d.ok ? '操作成功。' : '操作失败。');
        if (d.ok) { if (d.type === 'modelSaved' && Number.isInteger(d.index)) editingIndex = d.index; else editingIndex = -1; sendHost({type:'getModels'}); }
      } else if (d.type === 'activeModelChanged') {
        $('settingsStatus').textContent = d.message || '';
      } else if (d.type === 'testStarted') {
        $('settingsStatus').textContent = d.message || '正在测试...';
      } else if (d.type === 'testResult') {
        $('testModel').disabled = false;
        $('settingsStatus').textContent = (d.ok ? '✓ ' : '✕ ') + (d.message || '');
        $('settingsStatus').classList.toggle('success',!!d.ok);
        $('settingsStatus').classList.toggle('error',!d.ok);
      } else if (d.type === 'openSettings') {
        showSettings();
      } else if (d.type === 'error') {
        $('settingsStatus').textContent = d.message || '发生错误。';
      }
    });
    sendHost({type:'getModels'});
  }
})();
