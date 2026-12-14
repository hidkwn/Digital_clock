#pragma once
#include <pgmspace.h>

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="ko">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>스마트 탁상시계</title>
  <style>
    body { text-align: center; font-family: sans-serif; margin: 20px 15px; background: #f4f4f9; }
    .box { background: #fff; padding: 20px; border-radius: 12px; max-width: 360px; margin: auto; box-shadow: 0 4px 12px rgba(0,0,0,0.1); }
    .header-row { display: flex; justify-content: space-between; align-items: center; margin-bottom: 14px; }
    h1 { color: #333; font-size: 20px; margin: 0; }
    .help-btn { background: #e9ecef; color: #495057; border: 1px solid #ced4da; border-radius: 20px; padding: 5px 11px; font-size: 13px; font-weight: bold; cursor: pointer; }
    .help-btn:hover { background: #dee2e6; }
    h2 { color: #555; font-size: 16px; margin-top: 18px; border-bottom: 1px solid #eee; padding-bottom: 8px; text-align: left; }
    .lcd-label { font-size: 12px; color: #666; text-align: left; margin-bottom: 5px; font-weight: bold; }
    .lcd-nav, .nav { display: flex; gap: 6px; margin-bottom: 14px; }
    .lcd-btn, .nav-btn { flex: 1; padding: 10px 4px; border-radius: 8px; border: none; cursor: pointer; font-weight: bold; font-size: 14px; }
    .lcd-btn { background: #ede9fe; color: #5b21b6; }
    .lcd-btn.active { background: #6f42c1; color: #fff; }
    .nav-btn { background: #e9ecef; color: #495057; }
    .nav-btn.active { background: #198754; color: #fff; }
    input[type='time'] { font-size: 20px; padding: 8px; margin: 8px 0; border: 1px solid #ccc; border-radius: 6px; width: 100%; box-sizing: border-box; }
    input[type='text'] { flex: 1; font-size: 15px; padding: 9px 10px; border: 1px solid #ccc; border-radius: 6px; }
    .btn { font-size: 15px; padding: 10px; border: none; border-radius: 6px; cursor: pointer; color: #fff; width: 100%; margin-top: 8px; }
    .btn-add { background: #007BFF; }
    .btn-stop { background: #DC3545; font-weight: bold; font-size: 16px; padding: 11px; margin-bottom: 10px; }
    .btn-news { background: #0d6efd; font-weight: bold; }
    .btn-todo-add { background: #198754; width: auto; margin-top: 0; padding: 9px 14px; }
    .list { list-style: none; padding: 0; margin: 10px 0; }
    .item { display: flex; justify-content: space-between; align-items: center; background: #f8f9fa; padding: 10px 12px; margin-bottom: 8px; border-radius: 8px; font-size: 15px; text-align: left; }
    .alarm-item { font-size: 18px; font-weight: bold; }
    .todo-left { display: flex; align-items: center; gap: 8px; word-break: break-word; flex: 1; margin-right: 8px; }
    .todo-done { text-decoration: line-through; color: #888; }
    .todo-form { display: flex; gap: 8px; margin-top: 10px; }
    .btn-del { background: #6c757d; color: #fff; border-radius: 4px; padding: 5px 10px; font-size: 13px; border: none; cursor: pointer; }
    .empty { color: #888; font-size: 14px; padding: 14px 0; text-align: center; }

    /* 도움말 모달 스타일 */
    .modal-overlay { display: none; position: fixed; inset: 0; background: rgba(0,0,0,0.5); z-index: 100; align-items: center; justify-content: center; padding: 16px; }
    .modal-overlay.open { display: flex; }
    .modal { background: #fff; border-radius: 12px; max-width: 340px; width: 100%; padding: 20px; text-align: left; box-shadow: 0 8px 24px rgba(0,0,0,0.2); max-height: 85vh; overflow-y: auto; }
    .modal h3 { margin: 0 0 12px; font-size: 18px; color: #222; border-bottom: 2px solid #6f42c1; padding-bottom: 8px; }
    .help-item { margin-bottom: 12px; font-size: 13.5px; line-height: 1.5; color: #444; }
    .help-item b { display: block; color: #111; font-size: 14px; margin-bottom: 2px; }
    .btn-close { background: #6f42c1; margin-top: 6px; font-weight: bold; }
  </style>
</head>
<body>
  <div class="box">
    <div class="header-row">
      <h1>스마트 탁상시계</h1>
      <button class="help-btn" onclick="toggleHelp(true)">? 도움말</button>
    </div>

    <div class="lcd-label">시계 액정 화면 선택</div>
    <div class="lcd-nav">
      <button class="lcd-btn" id="lcd-0" onclick="setLcd(0)">시계 화면</button>
      <button class="lcd-btn" id="lcd-1" onclick="setLcd(1)">할일 목록</button>
      <button class="lcd-btn" id="lcd-2" onclick="setLcd(2)">뉴스 보기</button>
    </div>

    <div class="nav">
      <button class="nav-btn active" id="tab-alarm" onclick="showTab('alarm')">알람</button>
      <button class="nav-btn" id="tab-todo" onclick="showTab('todo')">할일 (<span id="todo-cnt">0</span>)</button>
      <button class="nav-btn" id="tab-news" onclick="showTab('news')">뉴스</button>
    </div>

    <!-- 알람 탭 -->
    <div id="view-alarm">
      <button class="btn btn-stop" onclick="api('/stop')">알람 끄기 (소리 멈춤)</button>
      <h2>새 알람 추가</h2>
      <form onsubmit="addAlarm(event)">
        <input type="time" id="alarm-time" required>
        <button type="submit" class="btn btn-add">+ 알람 목록에 추가</button>
      </form>
      <h2>저장된 알람 목록 (<span id="alarm-cnt">0</span> / 5)</h2>
      <ul class="list" id="alarm-list"></ul>
    </div>

    <!-- 할일 탭 -->
    <div id="view-todo" style="display:none;">
      <h2 style="margin-top:4px;">할일 목록 (<span id="todo-cnt-sub">0</span> / 12)</h2>
      <form class="todo-form" onsubmit="addTodo(event)">
        <input type="text" id="todo-text" maxlength="60" placeholder="새 할일 입력..." required>
        <button type="submit" class="btn btn-todo-add">추가</button>
      </form>
      <ul class="list" id="todo-list"></ul>
    </div>

    <!-- 뉴스 탭 -->
    <div id="view-news" style="display:none;">
      <h2 style="margin-top:4px;">실시간 주요 뉴스</h2>
      <button class="btn btn-news" onclick="api('/news/refresh')">뉴스 지금 새로고침</button>
      <ul class="list" id="news-list"></ul>
    </div>
  </div>

  <!-- 도움말 팝업 모달 -->
  <div class="modal-overlay" id="help-modal" onclick="if(event.target===this) toggleHelp(false)">
    <div class="modal">
      <h3>스마트 탁상시계 사용 안내</h3>
      <div class="help-item">
        <b>1. 시계 액정 화면 선택</b>
        시계 본체의 TFT LCD 화면을 <b>시계 화면</b>(날짜·시간·요일·날씨·실내 온습도), <b>할일 목록</b>, <b>뉴스 보기</b> 중 원하는 모드로 즉시 전환합니다.
      </div>
      <div class="help-item">
        <b>2. 알람 설정 (최대 5개)</b>
        원하는 시각을 선택해 알람을 추가할 수 있습니다. 지정된 시각이 되면 부저가 15초간 울리며, 상단 <b>알람 끄기</b> 버튼으로 즉시 멈출 수 있습니다.
      </div>
      <div class="help-item">
        <b>3. 할일 목록 (최대 12개)</b>
        한글 할일을 등록하고 체크박스로 완료 여부를 관리합니다. 등록된 내용은 시계 액정 화면에도 실시간으로 동기화됩니다.
      </div>
      <div class="help-item">
        <b>4. 실시간 주요 뉴스</b>
        최신 한국어 뉴스 헤드라인 4건을 불러와 표시합니다. 30분마다 자동 갱신되며, <b>새로고침</b> 버튼으로 수동 업데이트가 가능합니다.
      </div>
      <div class="help-item" style="margin-bottom:0;">
        <b>5. 데이터 자동 저장</b>
        등록한 알람과 할일 목록은 기기 내부 플래시 메모리(LittleFS)에 저장되어 전원을 껐다 켜도 유지됩니다.
      </div>
      <button class="btn btn-close" onclick="toggleHelp(false)">확인</button>
    </div>
  </div>

  <script>
    let currentTab = 'alarm';

    function toggleHelp(open) {
      document.getElementById('help-modal').classList.toggle('open', open);
    }

    function showTab(tab) {
      currentTab = tab;
      ['alarm', 'todo', 'news'].forEach(t => {
        document.getElementById('view-' + t).style.display = (t === tab) ? 'block' : 'none';
        document.getElementById('tab-' + t).classList.toggle('active', t === tab);
      });
    }

    async function api(url) {
      await fetch(url);
      await loadState();
    }

    function setLcd(mode) {
      const names = ['clock', 'todo', 'news'];
      api('/tft?mode=' + names[mode]);
    }

    function addAlarm(e) {
      e.preventDefault();
      const val = document.getElementById('alarm-time').value;
      if (val) api('/add?time=' + encodeURIComponent(val));
    }

    function addTodo(e) {
      e.preventDefault();
      const inp = document.getElementById('todo-text');
      const val = inp.value.trim();
      if (!val) return;
      inp.value = '';
      api('/todo/add?text=' + encodeURIComponent(val));
    }

    function esc(s) {
      return s.replace(/[&<>"']/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
    }

    async function loadState() {
      const res = await fetch('/api/state');
      const data = await res.json();

      [0, 1, 2].forEach(m => {
        document.getElementById('lcd-' + m).classList.toggle('active', data.tftMode === m);
      });

      document.getElementById('alarm-cnt').textContent = data.alarms.length;
      document.getElementById('alarm-list').innerHTML = data.alarms.length === 0
        ? '<li class="empty">저장된 알람이 없습니다.</li>'
        : data.alarms.map((a, i) => `<li class="item alarm-item"><span>${a}</span><button class="btn-del" onclick="api('/delete?idx=${i}')">삭제</button></li>`).join('');

      document.getElementById('todo-cnt').textContent = data.todos.length;
      document.getElementById('todo-cnt-sub').textContent = data.todos.length;
      document.getElementById('todo-list').innerHTML = data.todos.length === 0
        ? '<li class="empty">등록된 할일이 없습니다.</li>'
        : data.todos.map((t, i) => `
            <li class="item">
              <label class="todo-left">
                <input type="checkbox" ${t.done ? 'checked' : ''} onchange="api('/todo/toggle?idx=${i}')">
                <span class="${t.done ? 'todo-done' : ''}">${esc(t.text)}</span>
              </label>
              <button class="btn-del" onclick="api('/todo/delete?idx=${i}')">삭제</button>
            </li>`).join('');

      document.getElementById('news-list').innerHTML = data.news.length === 0
        ? '<li class="empty">표시할 뉴스가 없습니다.</li>'
        : data.news.map((n, i) => `<li class="item"><b>${i + 1}.</b>&nbsp;${esc(n)}</li>`).join('');
    }

    loadState();
  </script>
</body>
</html>
)rawliteral";