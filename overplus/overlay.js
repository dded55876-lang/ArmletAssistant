const $ = id => document.getElementById(id);
let clock = 0;
let roshDeathAt = null;
let lastClock = null;

const fmt = seconds => {
  const s = Math.max(0, Math.floor(seconds));
  return String(Math.floor(s / 60)).padStart(2, '0') + ':' + String(s % 60).padStart(2, '0');
};
const clampPercent = value => Math.max(0, Math.min(100, Number(value) || 0));

function setTimer(el, left) {
  el.textContent = fmt(left);
  el.className = 'v ' + (left <= 10 ? 'now' : left <= 30 ? 'soon' : '');
}
function nextEvent(time, interval, firstAt) {
  if (time < firstAt) return firstAt - time;
  const remainder = (time - firstAt) % interval;
  return remainder === 0 ? interval : interval - remainder;
}
function updateTimers() {
  setTimer($('bounty'), nextEvent(clock, 180, 0));
  setTimer($('power'), nextEvent(clock, 120, 360));
  setTimer($('wisdom'), nextEvent(clock, 420, 420));

  if (roshDeathAt === null) {
    $('rosh').textContent = 'не отмечен';
    $('rosh').className = 'v ok';
    return;
  }
  const earliest = roshDeathAt + 480 - clock;
  const latest = roshDeathAt + 660 - clock;
  if (latest > 0) {
    $('rosh').textContent = earliest > 0 ? fmt(earliest) + ' – ' + fmt(latest) : 'окно: ' + fmt(latest);
    $('rosh').className = 'v ' + (earliest > 0 ? 'now' : 'soon');
  } else {
    $('rosh').textContent = 'окно прошло';
    $('rosh').className = 'v soon';
  }
}

window.overlayAPI.onRoshan(() => {
  roshDeathAt = clock;
  updateTimers();
});

window.overlayAPI.onGsi(data => {
  const map = data.map || {};
  const player = data.player || {};
  const hero = data.hero || {};
  if (typeof map.clock_time !== 'number') return;

  clock = map.clock_time;
  if (lastClock !== null && clock < lastClock - 30) roshDeathAt = null;
  lastClock = clock;

  $('clock').textContent = (clock < 0 ? '-' : '') + fmt(Math.abs(clock));
  $('status').style.display = 'none';
  $('gpm').textContent = (player.gpm ?? '--') + ' / ' + (player.xpm ?? '--');
  $('kda').textContent = (player.kills ?? 0) + ' / ' + (player.deaths ?? 0) + ' / ' + (player.assists ?? 0);
  $('lh').textContent = (player.last_hits ?? 0) + ' / ' + (player.denies ?? 0);
  $('gold').textContent = player.gold ?? '--';

  if (hero.name) {
    $('hero').textContent = hero.name.replace('npc_dota_hero_', '').replace(/_/g, ' ');
    $('lvl').textContent = hero.level != null ? 'ур. ' + hero.level : '';
    $('hp').style.width = clampPercent(hero.health_percent) + '%';
    $('mp').style.width = clampPercent(hero.mana_percent) + '%';
  }

  if (hero.buyback_cooldown > 0) {
    $('bb').textContent = 'КД ' + fmt(hero.buyback_cooldown);
    $('bb').className = 'v now';
  } else if (hero.buyback_cost != null) {
    const canBuyback = Number(player.gold || 0) >= Number(hero.buyback_cost);
    $('bb').textContent = String(hero.buyback_cost) + (canBuyback ? ' ✔' : ' ✘');
    $('bb').className = 'v ' + (canBuyback ? 'ok' : 'soon');
  } else {
    $('bb').textContent = '--';
    $('bb').className = 'v';
  }
  updateTimers();
});

setInterval(updateTimers, 1000);
