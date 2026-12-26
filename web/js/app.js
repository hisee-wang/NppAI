(() => {
  'use strict';
  const $ = id => document.getElementById(id);
  let history = [], attachments = [], busy = false;
  let models = [], activeModel = 0, editingIndex = -1;

  const sendHost = message => {
    if (window.chrome && chrome.webview) chrome.webview.postMessage(JSON.stringify(message));
    else console.log('NppAI host message', message);
  };
  const esc = value => String(value ?? '').replace(/[&<>"']/g, c => ({
    '&':'&amp;', '<':'&lt;', '>':'&gt;', '"':'&quot;', "'":'&#39;'
  }[c]));
  function md(value) {
    if (window.markdownit) return window.markdownit({html:false,linkify:true,breaks:true}).render(value);
    return '<pre>' + esc(value) + '</pre>';
  }
  function add(role, text) {
    const box = document.createElement('div');
    box.className = 'message';
    box.innerHTML = '<div class="role">' + (role === 'user' ? '你' : 'NppAI') +
      '</div><div class="bubble">' + (role === 'assistant' ? md(text) : '<p>' + esc(text).replace(/\n/g,'<br>') + '</p>') + '</div>';
    $('messages').appendChild(box);
    $('messages').scrollTop = $('messages').scrollHeight;
    return box.querySelector('.bubble');
  }
  function redrawAttachments() {
    $('attachments').innerHTML = attachments.map((a,i) =>
      '<span class="attachment">' + esc(a.label) + ' <a href="#" data-i="' + i + '">×</a></span>').join('');
    $('attachments').querySelectorAll('a').forEach(a => a.onclick = e => {
      e.preventDefault(); attachments.splice(Number(a.dataset.i),1); redrawAttachments();
    });
  }
  function doSend() {
    const question = $('prompt').value.trim();
    if (!question || busy) return;
    const context = attachments.map(a => '[Context: ' + a.label + ']\n' + a.content).join('\n\n');
    const userText = (context ? context + '\n\n' : '') + question;
    history.push({role:'user',content:userText});
    add('user', question + (attachments.length ? '\n\n已附加 ' + attachments.length + ' 项上下文' : ''));
    attachments = []; redrawAttachments(); $('prompt').value = '';
    const bubble = add('assistant','');
    window.__nppaiCurrent = bubble;
    busy = true; $('status').textContent = '正在生成...';
    sendHost({type:'send',messages:history});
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

  $('send').onclick = doSend;
  $('prompt').addEventListener('keydown', e => {
    if (e.key === 'Enter' && !e.shiftKey) { e.preventDefault(); doSend(); }
  });
  $('stop').onclick = () => sendHost({type:'stop'});
  $('selection').onclick = () => sendHost({type:'addSelection'});
  $('document').onclick = () => sendHost({type:'addDocument'});
  $('file').onclick = () => alert('文件选择器将在后续版本接入；当前可先将文件内容复制到上下文。');
  $('clear').onclick = () => { history=[]; $('messages').innerHTML=''; };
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
        const bubble = window.__nppaiCurrent;
        if (bubble) {
          const raw = (bubble.dataset.raw || '') + d.text;
          bubble.dataset.raw = raw; bubble.innerHTML = md(raw);
          $('messages').scrollTop = $('messages').scrollHeight;
        }
      } else if (d.type === 'done') {
        busy = false; $('status').textContent = d.ok ? '完成' : (d.message || '请求失败');
        if (window.__nppaiCurrent) {
          history.push({role:'assistant',content:window.__nppaiCurrent.dataset.raw || ''});
          window.__nppaiCurrent = null;
        }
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
