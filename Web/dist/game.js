/**
 * Physic Smasher — 2D Side-Scrolling Physics Action Runner (TypeScript Web Edition)
 * UE5 C++ 버전(PhysicGameState, PhysicPlayerCharacter, ObjectWaveSpawner, PhysicHUDWidget)과
 * 동일한 게임플레이 루프·판정·밸런스·시각 연출을 60fps HTML5 Canvas + TypeScript로 구현했습니다.
 */
import { physicAudio } from "./audio.js";
function getRequiredElement(id) {
    const node = document.getElementById(id);
    if (!node) {
        throw new Error(`Required DOM element not found: #${id}`);
    }
    return node;
}
function drawRoundedRect(context, x, y, w, h, r) {
    const radius = Math.min(r, w / 2, h / 2);
    context.beginPath();
    context.moveTo(x + radius, y);
    context.arcTo(x + w, y, x + w, y + h, radius);
    context.arcTo(x + w, y + h, x, y + h, radius);
    context.arcTo(x, y + h, x, y, radius);
    context.arcTo(x, y, x + w, y, radius);
    context.closePath();
}
const canvas = getRequiredElement("game-canvas");
const rawCtx = canvas.getContext("2d");
if (!rawCtx) {
    throw new Error("2D Canvas context is not available.");
}
const ctx = rawCtx;
// 논리 좌표계 (1600x900, 넓은 예측 비행 시야 확보)
const W = 1600;
const H = 900;
const GROUND_Y = 720;
const PLAYER_BASE_X = 215;
const PLAYER_DODGE_X = 148;
const RETICLE_OFFSET_X = 108;
const SPAWN_X = 1660;
const LANE_Y = {
    high: GROUND_Y - 225,
    mid: GROUND_Y - 135,
    low: GROUND_Y - 52,
};
const el = {
    leftHud: getRequiredElement("left-hud"),
    hpText: getRequiredElement("hp-text"),
    hpBarFill: getRequiredElement("hp-bar-fill"),
    healBadge: getRequiredElement("heal-badge"),
    stanceText: getRequiredElement("stance-text"),
    waveText: getRequiredElement("wave-text"),
    feedbackBanner: getRequiredElement("feedback-banner"),
    scoreText: getRequiredElement("score-text"),
    bestScoreText: getRequiredElement("best-score-text"),
    comboText: getRequiredElement("combo-text"),
    chainText: getRequiredElement("chain-text"),
    timeText: getRequiredElement("time-text"),
    tutorialPopup: getRequiredElement("tutorial-popup"),
    tutorialTitle: getRequiredElement("tutorial-title"),
    tutorialPrompt: getRequiredElement("tutorial-prompt"),
    bottomHud: getRequiredElement("bottom-hud"),
    feverLabel: getRequiredElement("fever-label"),
    feverBarFill: getRequiredElement("fever-bar-fill"),
    gameoverModal: getRequiredElement("gameover-modal"),
    gameoverSummary: getRequiredElement("gameover-summary"),
    pauseModal: getRequiredElement("pause-modal"),
    pauseSummary: getRequiredElement("pause-summary"),
    btnToggleDemo: getRequiredElement("btn-toggle-demo"),
    chkTutorial: getRequiredElement("chk-tutorial"),
    chkBgm: getRequiredElement("chk-bgm"),
    startOverlay: getRequiredElement("start-overlay"),
};
const SAVE_KEY = "physic_smasher_web_career_v1";
function loadCareer() {
    try {
        const raw = localStorage.getItem(SAVE_KEY);
        if (raw) {
            const parsed = JSON.parse(raw);
            return {
                bestScore: parsed.bestScore ?? 0,
                bestCombo: parsed.bestCombo ?? 0,
                bestChain: parsed.bestChain ?? 0,
                totalSmashed: parsed.totalSmashed ?? 0,
                tutorialEnabled: parsed.tutorialEnabled !== false,
                bgmEnabled: parsed.bgmEnabled !== false,
            };
        }
    }
    catch {
        // Ignore storage/parse errors
    }
    return {
        bestScore: 0,
        bestCombo: 0,
        bestChain: 0,
        totalSmashed: 0,
        tutorialEnabled: true,
        bgmEnabled: true,
    };
}
function saveCareer(data) {
    try {
        localStorage.setItem(SAVE_KEY, JSON.stringify(data));
    }
    catch {
        // Ignore storage quota errors
    }
}
function formatCompactScore(score) {
    const abs = Math.abs(Math.floor(score));
    const sign = score < 0 ? "-" : "";
    if (abs < 1000)
        return `${sign}${abs}`;
    const trim = (s) => s.replace(/\.0+$/, "").replace(/(\.\d*[1-9])0+$/, "$1");
    if (abs >= 999950000)
        return `${sign}${trim((abs / 1e9).toFixed(2))}B`;
    if (abs >= 999950) {
        const m = abs / 1e6;
        return `${sign}${trim(m < 10 ? m.toFixed(2) : m.toFixed(1))}M`;
    }
    return `${sign}${trim((abs / 1e3).toFixed(1))}K`;
}
function formatPlayTime(sec) {
    const total = Math.max(0, Math.floor(sec));
    const h = Math.floor(total / 3600);
    const m = Math.floor((total % 3600) / 60);
    const s = total % 60;
    const pad = (n) => String(n).padStart(2, "0");
    return h > 0 ? `${h}:${pad(m)}:${pad(s)}` : `${pad(m)}:${pad(s)}`;
}
// 결정론적 시드 난수(고정 패턴 학습용)
let rngState = 0x20261128;
function resetDeterministicRng() {
    rngState = 0x20261128;
}
function nextRand() {
    rngState = (Math.imul(rngState, 1664525) + 1013904223) >>> 0;
    return rngState / 4294967296;
}
const career = loadCareer();
el.chkTutorial.checked = career.tutorialEnabled;
el.chkBgm.checked = career.bgmEnabled;
physicAudio.bgmEnabled = el.chkBgm.checked;
const state = {
    started: false,
    paused: false,
    tutorialPaused: false,
    activeTutorial: null,
    shownTutorials: new Set(),
    gameOver: false,
    autoDemo: false,
    score: 0,
    combo: 0,
    maxCombo: career.bestCombo,
    maxChain: career.bestChain,
    totalSmashed: career.totalSmashed,
    bestScore: career.bestScore,
    hp: 6,
    maxHp: 6,
    healEffectTimer: 0,
    lastHealAmount: 1,
    fever: 0,
    feverActive: false,
    feverTimer: 0,
    feverDuration: 6.5,
    elapsed: 0,
    wave: 1,
    speedMult: 1.0,
    reachMult: 1.0,
    feverGainMult: 1.0,
    chainScoreMult: 1.0,
    bannerText: "",
    bannerColor: "#ffe854",
    bannerTimer: 0,
    shakeTrauma: 0,
    hitStopTimer: 0,
    floorScroll: 0,
    bgScroll: 0,
    pulseTime: 0,
    spawnTimer: 1.0,
    patternCounter: 0,
    player: {
        x: PLAYER_BASE_X,
        y: GROUND_Y,
        vy: 0,
        stance: "standing",
        crouchHeld: false,
        dodgeTimer: 0,
        dodgeCooldown: 0,
        stunTimer: 0,
        hurtInvulnTimer: 0,
        attackType: null,
        attackTimer: 0,
        attackLane: "mid",
        ultCooldown: 0,
        animTime: 0,
    },
    objects: [],
    fragments: [],
    floatingTexts: [],
    shockwaves: [],
};
function showBanner(text, color = "#ffe854", duration = 1.1) {
    state.bannerText = text;
    state.bannerColor = color;
    state.bannerTimer = duration;
}
function addFloatingText(x, y, text, color, scale = 1.0) {
    state.floatingTexts.push({ x, y, vy: -70, text, color, scale, life: 0.9, maxLife: 0.9 });
}
function spawnFragments(x, y, color, count = 8, launchRight = false) {
    for (let i = 0; i < count; i++) {
        const ang = launchRight ? (-0.4 + Math.random() * 0.8) : (Math.random() * Math.PI * 2);
        const spd = launchRight ? (380 + Math.random() * 480) : (180 + Math.random() * 420);
        state.fragments.push({
            x,
            y,
            vx: Math.cos(ang) * spd + (launchRight ? 260 : 80),
            vy: Math.sin(ang) * spd - (140 + Math.random() * 220),
            rot: Math.random() * Math.PI * 2,
            vrot: (Math.random() - 0.5) * 16,
            size: 10 + Math.random() * 14,
            color,
            life: 0.75 + Math.random() * 0.45,
            maxLife: 1.2,
        });
    }
}
function triggerCameraImpact(intensity) {
    state.shakeTrauma = Math.min(1.5, state.shakeTrauma + intensity * 0.65);
}
function persistCareer() {
    career.bestScore = state.bestScore;
    career.bestCombo = state.maxCombo;
    career.bestChain = state.maxChain;
    career.totalSmashed = state.totalSmashed;
    career.tutorialEnabled = el.chkTutorial.checked;
    career.bgmEnabled = el.chkBgm.checked;
    saveCareer(career);
}
function resetRound() {
    resetDeterministicRng();
    state.gameOver = false;
    state.paused = false;
    state.tutorialPaused = false;
    state.activeTutorial = null;
    state.score = 0;
    state.combo = 0;
    state.hp = state.maxHp;
    state.healEffectTimer = 0;
    state.fever = 0;
    state.feverActive = false;
    state.feverTimer = 0;
    state.elapsed = 0;
    state.wave = 1;
    state.speedMult = 1.0;
    state.reachMult = 1.0;
    state.feverGainMult = 1.0;
    state.chainScoreMult = 1.0;
    state.spawnTimer = 0.95;
    state.patternCounter = 0;
    state.shakeTrauma = 0;
    state.hitStopTimer = 0;
    state.objects = [];
    state.fragments = [];
    state.floatingTexts = [];
    state.shockwaves = [];
    const p = state.player;
    p.x = PLAYER_BASE_X;
    p.y = GROUND_Y;
    p.vy = 0;
    p.stance = "standing";
    p.crouchHeld = false;
    p.dodgeTimer = 0;
    p.dodgeCooldown = 0;
    p.stunTimer = 0;
    p.hurtInvulnTimer = 0;
    p.attackType = null;
    p.attackTimer = 0;
    p.ultCooldown = 0;
    showBanner("🥊 붉은 상자는 주먹[J] 격파!  🦵 푸른 드럼은 발차기[K] 반사!  ⚡ [Q/L] 필살기!", "#ffed52", 3.0);
    el.gameoverModal.classList.add("hidden");
    el.pauseModal.classList.add("hidden");
    el.tutorialPopup.classList.add("hidden");
    refreshHUD();
}
function addFever(amount) {
    if (state.gameOver || (state.feverActive && amount > 0))
        return;
    const scaled = amount > 0 ? amount * state.feverGainMult : amount;
    state.fever = Math.max(0, Math.min(100, state.fever + scaled));
    if (!state.feverActive && state.fever >= 100) {
        state.feverActive = true;
        state.feverTimer = state.feverDuration;
        physicAudio.playSFX("fever", 1.0);
        showBanner("🌟 FEVER TIME 발동!! 모든 물건 만능 격파 & 점수 2배! 🌟", "#ffe524", 2.1);
    }
}
function restoreHealth(amount = 1) {
    if (state.gameOver || state.hp >= state.maxHp)
        return;
    state.hp = Math.min(state.maxHp, state.hp + amount);
    state.healEffectTimer = 1.35;
    state.lastHealAmount = amount;
    physicAudio.playSFX("fever", 1.35);
    showBanner(`💖 체력 +${amount} 회복! (${state.hp} / ${state.maxHp})`, "#59ff9e", 1.5);
}
function applyDamage(dmg, reason) {
    if (state.gameOver || state.player.hurtInvulnTimer > 0)
        return;
    state.hp = Math.max(0, state.hp - dmg);
    state.combo = 0;
    state.player.hurtInvulnTimer = 0.75;
    triggerCameraImpact(0.95);
    physicAudio.playSFX("hurt");
    if (state.hp <= 0) {
        state.gameOver = true;
        persistCareer();
        showBanner("💀 GAME OVER! [R] 또는 [Enter] 키로 즉시 재도전", "#ff3b4d", 10.0);
        el.gameoverSummary.textContent =
            `Final Score: ${formatCompactScore(state.score)}  (Saved Best: ${formatCompactScore(state.bestScore)})\n` +
                `Play Time: ${formatPlayTime(state.elapsed)}  |  Reached Wave: ${state.wave}\n` +
                `Max Combo: ${state.maxCombo} HIT  |  Max Bowling Chain: ${state.maxChain}\n` +
                `Career Smashed: ${state.totalSmashed}`;
        el.gameoverModal.classList.remove("hidden");
    }
    else {
        showBanner(`💔 피격! ${reason} (남은 체력: ${state.hp} / ${state.maxHp})`, "#ff4558", 1.35);
    }
}
function registerHit(basePoints, judgement, attackType, launchedKick, grantFever = true) {
    if (state.gameOver)
        return;
    state.totalSmashed++;
    state.combo++;
    if (state.combo > state.maxCombo)
        state.maxCombo = state.combo;
    const jMult = judgement === "PERFECT" ? 1.5 : judgement === "GREAT" ? 1.25 : 1.0;
    const cMult = 1.0 + Math.min(state.combo * 0.05, 2.0);
    const fMult = state.feverActive ? 2.0 : 1.0;
    const pts = Math.round(basePoints * jMult * cMult * fMult);
    state.score += pts;
    if (state.score > state.bestScore) {
        state.bestScore = state.score;
        persistCareer();
    }
    if (grantFever)
        addFever(judgement === "PERFECT" ? 8.5 : 5.5);
    const color = judgement === "PERFECT" ? "#ffe030" : judgement === "GREAT" ? "#45d9ff" : "#8cf58c";
    const actionLabel = launchedKick ? "🦵 발차기 반사!" : attackType === "punch" ? "🥊 주먹 격파!" : "🦵 발차기 격파!";
    showBanner(`${judgement}! ${actionLabel} (+${formatCompactScore(pts)})`, color, 0.9);
}
function registerChain(chainIdx, basePoints) {
    if (state.gameOver)
        return;
    state.totalSmashed++;
    state.combo++;
    if (state.combo > state.maxCombo)
        state.maxCombo = state.combo;
    if (chainIdx > state.maxChain)
        state.maxChain = chainIdx;
    const pts = Math.round(basePoints * Math.min(10, chainIdx) * (state.feverActive ? 3.0 : 2.0) * state.chainScoreMult);
    state.score += pts;
    if (state.score > state.bestScore) {
        state.bestScore = state.score;
        persistCareer();
    }
    addFever(6.5);
    showBanner(`🔥 ${chainIdx} CHAIN 연쇄 폭파!! (+${formatCompactScore(pts)})`, "#2eeaff", 1.2);
}
function handleWaveAdvanced(newWave) {
    physicAudio.playSFX("fever", 1.15);
    const perkIdx = (newWave - 2) % 3;
    if (perkIdx === 0) {
        state.reachMult = Math.min(1.48, state.reachMult + 0.12);
        showBanner(`⚡ WAVE ${newWave} 돌파! [달인의 안목] 타격 사거리 & PERFECT +12%!`, "#59f2ff", 2.4);
    }
    else if (perkIdx === 1) {
        state.feverGainMult = Math.min(1.50, state.feverGainMult + 0.12);
        showBanner(`🚨 BOSS WAVE ${newWave} 돌입! [기공 공명] 피버 충전 +12% & 보스 공세!`, "#ff7a33", 2.7);
    }
    else {
        state.chainScoreMult = Math.min(2.0, state.chainScoreMult + 0.25);
        restoreHealth(1);
        showBanner(`🛡️ WAVE ${newWave} 돌파! [금강불괴] 연쇄 점수 +25% & 체력 +1 회복!`, "#6eff8c", 2.5);
    }
}
// =========================================================================
// 웨이브 스포너 (초반 완화 -> 후반 가속 + 보스 후속 간격 웨이브별 동적 스케일링)
// =========================================================================
function spawnNextObject() {
    const w = state.wave;
    const idx = state.patternCounter++;
    const baseSpeed = Math.min(1000, 600 + (w - 1) * 45) * state.speedMult;
    let weakness = "punch";
    let lane = "mid";
    let trajectory = "linear";
    let delay = Math.max(0.28, 0.88 - (w - 1) * 0.075) / Math.pow(state.speedMult, 0.55);
    if (w === 1) {
        const seq = ["punch", "punch", "kick", "punch", "free", "kick", "punch", "kick"];
        weakness = seq[idx % seq.length];
        lane = "mid";
        delay = 0.82 + nextRand() * 0.15;
    }
    else if (w === 2) {
        const r = nextRand();
        weakness = r < 0.36 ? "punch" : r < 0.68 ? "kick" : r < 0.84 ? "hazard" : "free";
        const lr = nextRand();
        lane = lr < 0.48 ? "mid" : lr < 0.74 ? "high" : "low";
    }
    else {
        const isBossWave = w % 3 === 0;
        const r = nextRand();
        if (isBossWave && idx % 5 === 2) {
            weakness = "boss";
            lane = "mid";
            delay = Math.max(0.65, 1.35 - Math.max(0, w - 3) * 0.16);
        }
        else {
            weakness = r < 0.32 ? "punch" : r < 0.62 ? "kick" : r < 0.80 ? "hazard" : r < 0.90 ? "free" : "boss";
            const lr = nextRand();
            lane = weakness === "boss" ? "mid" : (lr < 0.44 ? "mid" : lr < 0.72 ? "high" : "low");
            if (weakness === "boss") {
                delay = Math.max(0.65, 1.35 - Math.max(0, w - 3) * 0.16);
            }
        }
        if (weakness !== "boss" && nextRand() < 0.18) {
            trajectory = nextRand() < 0.5 ? "parabolic" : "bouncing";
        }
    }
    const objSpeed = weakness === "boss" ? baseSpeed * 0.82 : baseSpeed;
    const targetY = LANE_Y[lane];
    state.objects.push({
        x: SPAWN_X,
        y: trajectory === "parabolic" ? targetY - 120 : targetY,
        baseY: targetY,
        vx: -objSpeed,
        vy: 0,
        lane,
        weakness,
        armorBroken: false,
        trajectory,
        reflected: false,
        chainCount: 0,
        dodgedChecked: false,
        radius: weakness === "boss" ? 44 : 34,
        rot: 0,
        baseScore: weakness === "boss" ? 300 : weakness === "free" ? 180 : 120,
        age: 0,
    });
    state.spawnTimer = delay;
}
// =========================================================================
// 플레이어 액션 (주먹 / 발차기 / 점프 / 숙이기 / 회피 / 필살기)
// =========================================================================
function getActiveLane() {
    const p = state.player;
    if (p.stance === "jumping")
        return "high";
    if (p.stance === "crouching")
        return "low";
    return "mid";
}
function doJump() {
    if (state.paused || state.gameOver || state.tutorialPaused)
        return;
    const p = state.player;
    if (p.stance === "stunned" || p.stance === "jumping")
        return;
    p.stance = "jumping";
    p.vy = -860;
    physicAudio.playSFX("jump");
}
function setCrouch(down) {
    const p = state.player;
    p.crouchHeld = down;
    if (state.paused || state.gameOver || state.tutorialPaused)
        return;
    if (p.stance === "stunned" || p.stance === "jumping" || p.stance === "dodging")
        return;
    p.stance = down ? "crouching" : "standing";
}
function doDodge() {
    if (state.paused || state.gameOver || state.tutorialPaused)
        return;
    const p = state.player;
    if (p.stance === "stunned" || p.dodgeCooldown > 0)
        return;
    p.stance = "dodging";
    p.dodgeTimer = 0.40;
    p.dodgeCooldown = 0.50;
    physicAudio.playSFX("dodge");
}
function getWeaknessColor(w, armorBroken) {
    if (w === "boss" && armorBroken)
        return "#22b8ff";
    if (w === "punch")
        return "#ff4726";
    if (w === "kick")
        return "#1fb2ff";
    if (w === "free")
        return "#ffd824";
    if (w === "boss")
        return "#ff7818";
    return "#d426f2";
}
function doUltimate() {
    if (state.paused || state.gameOver || state.tutorialPaused)
        return;
    const p = state.player;
    if (p.ultCooldown > 0 || state.fever < 50) {
        if (state.fever < 50)
            showBanner("⚡ 필살기는 피버 게이지 50% 이상일 때 발동됩니다!", "#ffaa44", 0.9);
        return;
    }
    state.fever = Math.max(0, state.fever - 50);
    p.ultCooldown = 3.2;
    physicAudio.playSFX("ult");
    triggerCameraImpact(1.2);
    state.shockwaves.push({ x: p.x + 60, y: p.y - 110, r: 20, maxR: 1500, life: 0.42, maxLife: 0.42 });
    let blasted = 0;
    for (let i = state.objects.length - 1; i >= 0; i--) {
        const o = state.objects[i];
        if (!o.reflected && o.x < W + 60 && o.x > p.x - 100) {
            spawnFragments(o.x, o.y, getWeaknessColor(o.weakness, o.armorBroken), 10, true);
            registerHit(o.baseScore, "PERFECT", "punch", false, false);
            state.objects.splice(i, 1);
            blasted++;
        }
    }
    showBanner(`💥 기공 충격파 발동! (${blasted}개 광역 격파!)`, "#47f0ff", 1.3);
}
function doAttack(attackType) {
    if (state.paused || state.gameOver || state.tutorialPaused)
        return;
    const p = state.player;
    if (p.stance === "stunned")
        return;
    const lane = getActiveLane();
    p.attackType = attackType;
    p.attackTimer = 0.22;
    p.attackLane = lane;
    const reach = 270 * state.reachMult;
    const perfectWindow = 64 * state.reachMult;
    const strikeCenterX = p.x + RETICLE_OFFSET_X;
    let bestObj = null;
    let bestDist = Infinity;
    for (const o of state.objects) {
        if (o.reflected)
            continue;
        const dx = o.x - p.x;
        if (dx < -45 || dx > reach)
            continue;
        const laneY = LANE_Y[lane];
        const dy = Math.abs(o.y - laneY);
        if (dy > 96)
            continue;
        const dist = Math.abs(o.x - strikeCenterX);
        if (dist < bestDist) {
            bestDist = dist;
            bestObj = o;
        }
    }
    if (!bestObj) {
        physicAudio.playSFX("swing");
        return;
    }
    const effWeak = bestObj.weakness === "boss" && bestObj.armorBroken ? "kick" : bestObj.weakness;
    if (effWeak === "hazard" && !state.feverActive) {
        applyDamage(1, "보라 가시 기뢰 타격!");
        spawnFragments(bestObj.x, bestObj.y, "#d633ff", 10, false);
        state.objects.splice(state.objects.indexOf(bestObj), 1);
        return;
    }
    if (!state.feverActive) {
        const mismatch = (effWeak === "punch" && attackType === "kick") ||
            (effWeak === "kick" && attackType === "punch") ||
            (effWeak === "boss" && attackType === "kick");
        if (mismatch) {
            p.stance = "stunned";
            p.stunTimer = 0.24;
            state.combo = 0;
            physicAudio.playSFX("stun");
            triggerCameraImpact(0.45);
            showBanner(effWeak === "kick"
                ? "💥 가드 튕김! 푸른 드럼은 발차기[K]로 차야 합니다!"
                : effWeak === "boss"
                    ? "🛡️ 복합 장갑! 먼저 주먹[J]으로 외피를 깨세요!"
                    : "💥 약점 불일치! 붉은 상자는 주먹[J]으로 깨야 합니다!", "#ff7033", 1.3);
            return;
        }
    }
    const judgement = bestDist <= perfectWindow ? "PERFECT" : bestDist <= perfectWindow * 1.9 ? "GREAT" : "GOOD";
    if (bestObj.weakness === "boss" && !bestObj.armorBroken && !state.feverActive) {
        bestObj.armorBroken = true;
        bestObj.x += 230;
        physicAudio.playSFX("armor");
        spawnFragments(bestObj.x - 160, bestObj.y, "#ff7722", 10, false);
        addFloatingText(bestObj.x - 120, bestObj.y - 45, "ARMOR CRACK! → [K] 발차기!", "#ffae33", 1.15);
        triggerCameraImpact(0.65);
        state.hitStopTimer = 0.045;
        return;
    }
    if (attackType === "kick" && (effWeak === "kick" || bestObj.weakness === "boss" || effWeak === "free")) {
        const wasBoss = bestObj.weakness === "boss";
        bestObj.reflected = true;
        bestObj.vx = 1480;
        bestObj.vy = -40;
        bestObj.chainCount = 0;
        physicAudio.playSFX("kick");
        registerHit(bestObj.baseScore, judgement, "kick", true, true);
        addFloatingText(bestObj.x, bestObj.y - 45, `${judgement}! REFLECT!`, "#38e8ff", 1.15);
        triggerCameraImpact(0.70);
        state.hitStopTimer = 0.04;
        if (wasBoss)
            restoreHealth(1);
        return;
    }
    physicAudio.playSFX("punch");
    spawnFragments(bestObj.x, bestObj.y, getWeaknessColor(bestObj.weakness, bestObj.armorBroken), 12, false);
    registerHit(bestObj.baseScore, judgement, attackType, false, true);
    addFloatingText(bestObj.x, bestObj.y - 45, `${judgement}!`, judgement === "PERFECT" ? "#ffe638" : "#61e8ff", 1.15);
    triggerCameraImpact(0.55);
    state.hitStopTimer = 0.032;
    state.objects.splice(state.objects.indexOf(bestObj), 1);
}
// =========================================================================
// 1회성 인터랙티브 튜토리얼 일시정지 팝업
// =========================================================================
function checkInteractiveTutorial() {
    if (state.autoDemo || !el.chkTutorial.checked || state.tutorialPaused || state.paused || state.gameOver)
        return;
    for (const o of state.objects) {
        if (o.reflected)
            continue;
        const w = o.weakness === "boss" && o.armorBroken ? "kick" : o.weakness;
        if (state.shownTutorials.has(w))
            continue;
        const dx = o.x - state.player.x;
        if (dx >= 100 && dx <= 280) {
            state.shownTutorials.add(w);
            state.tutorialPaused = true;
            state.activeTutorial = { weakness: w, lane: o.lane };
            const lanePrefix = o.lane === "high" ? "[W/Space] 점프 후 " : o.lane === "low" ? "[S] 숙인 채 " : "";
            let title = "";
            let prompt = "";
            let borderColor = "#ffe047";
            let bg = "rgba(18, 28, 60, 0.95)";
            if (w === "punch") {
                title = "TUTORIAL (1회 안내) — 붉은 목재 상자 (주먹 약점)";
                prompt = `지금 ${lanePrefix}[J / 좌클릭] 을 눌러 격파하고 계속하세요!`;
                borderColor = "#ff7847";
                bg = "rgba(56, 14, 12, 0.95)";
            }
            else if (w === "kick") {
                title = "TUTORIAL (1회 안내) — 푸른 강철 드럼 (발차기 반사)";
                prompt = `지금 ${lanePrefix}[K / 우클릭] 을 눌러 차서 연쇄 폭파하세요!`;
                borderColor = "#47e8ff";
                bg = "rgba(10, 38, 68, 0.95)";
            }
            else if (w === "free") {
                title = "TUTORIAL (1회 안내) — 황금 크리스탈 (만능 보너스)";
                prompt = `지금 ${lanePrefix}[J] 주먹 또는 [K] 발차기 아무 키나 눌러 격파하세요!`;
                borderColor = "#ffe647";
                bg = "rgba(56, 42, 8, 0.95)";
            }
            else if (w === "boss") {
                title = "TUTORIAL (1회 안내) — 2단 복합 장갑 보스";
                prompt = "지금 [J / 좌클릭] 으로 붉은 장갑을 먼저 깬 뒤, 발차기 [K] 로 반사하세요!";
                borderColor = "#ffaa33";
                bg = "rgba(64, 24, 8, 0.95)";
            }
            else {
                title = "TUTORIAL (1회 안내) — 보라 가시 기뢰 (타격 금지!)";
                prompt = o.lane === "high"
                    ? "지금 [S] 숙이기(또는 [Shift] 회피)를 눌러 안전하게 피하세요!"
                    : o.lane === "low"
                        ? "지금 [W / Space] 점프(또는 [Shift] 회피)를 눌러 뛰어넘으세요!"
                        : "지금 [Shift / A] 회피 무적을 눌러 안전하게 통과하세요!";
                borderColor = "#eb66ff";
                bg = "rgba(48, 10, 60, 0.95)";
            }
            el.tutorialPopup.style.borderColor = borderColor;
            el.tutorialPopup.style.background = bg;
            el.tutorialTitle.style.color = borderColor;
            el.tutorialTitle.textContent = title;
            el.tutorialPrompt.textContent = prompt;
            el.tutorialPopup.classList.remove("hidden");
            break;
        }
    }
}
function handleTutorialKey(action) {
    if (!state.tutorialPaused || !state.activeTutorial)
        return false;
    const { weakness } = state.activeTutorial;
    const accept = action === "skip" ||
        ((weakness === "punch" || weakness === "boss") && action === "punch") ||
        (weakness === "kick" && action === "kick") ||
        (weakness === "free" && (action === "punch" || action === "kick")) ||
        (weakness === "hazard" && (action === "jump" || action === "crouch" || action === "dodge"));
    if (!accept)
        return false;
    state.tutorialPaused = false;
    state.activeTutorial = null;
    el.tutorialPopup.classList.add("hidden");
    if (action === "punch")
        doAttack("punch");
    else if (action === "kick")
        doAttack("kick");
    else if (action === "jump")
        doJump();
    else if (action === "crouch")
        setCrouch(true);
    else if (action === "dodge")
        doDodge();
    return true;
}
// =========================================================================
// AI 자동 시연 (-AutoDemo / [Tab])
// =========================================================================
function tickAutoDemo() {
    if (!state.autoDemo || state.gameOver || state.paused)
        return;
    const p = state.player;
    let nearest = null;
    let minDx = Infinity;
    for (const o of state.objects) {
        if (o.reflected)
            continue;
        const dx = o.x - p.x;
        if (dx > -10 && dx < minDx) {
            minDx = dx;
            nearest = o;
        }
    }
    if (!nearest) {
        if (p.crouchHeld)
            setCrouch(false);
        return;
    }
    if (state.fever >= 70 && state.objects.filter((o) => !o.reflected).length >= 3 && p.ultCooldown <= 0) {
        doUltimate();
        return;
    }
    const eff = nearest.weakness === "boss" && nearest.armorBroken ? "kick" : nearest.weakness;
    if (eff === "hazard" && !state.feverActive) {
        if (minDx < 220) {
            if (nearest.lane === "high")
                setCrouch(true);
            else if (nearest.lane === "low")
                doJump();
            else
                doDodge();
        }
        return;
    }
    if (nearest.lane === "low" && minDx < 260)
        setCrouch(true);
    else if (p.crouchHeld && nearest.lane !== "low")
        setCrouch(false);
    if (nearest.lane === "high" && minDx < 240 && p.stance !== "jumping")
        doJump();
    const sweetX = p.x + RETICLE_OFFSET_X;
    if (Math.abs(nearest.x - sweetX) < 52 && p.attackTimer <= 0.04) {
        const useKick = eff === "kick";
        doAttack(useKick ? "kick" : "punch");
    }
}
// =========================================================================
// 메인 업데이트 루프
// =========================================================================
function update(dt) {
    state.pulseTime += dt;
    physicAudio.updateBGMState(state.feverActive, state.paused || state.tutorialPaused || state.gameOver);
    if (!state.started || state.paused || state.tutorialPaused)
        return;
    if (state.hitStopTimer > 0) {
        state.hitStopTimer = Math.max(0, state.hitStopTimer - dt);
        return;
    }
    if (state.healEffectTimer > 0)
        state.healEffectTimer = Math.max(0, state.healEffectTimer - dt);
    if (state.bannerTimer > 0)
        state.bannerTimer = Math.max(0, state.bannerTimer - dt);
    state.shakeTrauma = Math.max(0, state.shakeTrauma - dt * 3.8);
    for (let i = state.fragments.length - 1; i >= 0; i--) {
        const f = state.fragments[i];
        f.vy += 1500 * dt;
        f.x += f.vx * dt;
        f.y += f.vy * dt;
        f.rot += f.vrot * dt;
        if (f.y > GROUND_Y - 6) {
            f.y = GROUND_Y - 6;
            f.vy *= -0.45;
            f.vx *= 0.78;
        }
        f.life -= dt;
        if (f.life <= 0)
            state.fragments.splice(i, 1);
    }
    for (let i = state.floatingTexts.length - 1; i >= 0; i--) {
        const ft = state.floatingTexts[i];
        ft.y += ft.vy * dt;
        ft.life -= dt;
        if (ft.life <= 0)
            state.floatingTexts.splice(i, 1);
    }
    for (let i = state.shockwaves.length - 1; i >= 0; i--) {
        const sw = state.shockwaves[i];
        sw.life -= dt;
        sw.r = sw.maxR * (1 - sw.life / sw.maxLife);
        if (sw.life <= 0)
            state.shockwaves.splice(i, 1);
    }
    if (state.gameOver)
        return;
    state.elapsed += dt;
    const computedWave = 1 + Math.floor(state.elapsed / 20.0);
    if (computedWave > state.wave) {
        state.wave = computedWave;
        handleWaveAdvanced(state.wave);
    }
    state.speedMult = Math.min(2.05, 1.0 + state.elapsed * 0.0095);
    if (state.feverActive) {
        state.feverTimer -= dt;
        state.fever = Math.max(0, (state.feverTimer / state.feverDuration) * 100);
        if (state.feverTimer <= 0) {
            state.feverActive = false;
            state.feverTimer = 0;
            state.fever = 0;
            showBanner("FEVER TIME 종료!", "#d8e0f5", 1.0);
        }
    }
    state.floorScroll = (state.floorScroll + 540 * state.speedMult * dt) % 128;
    state.bgScroll = (state.bgScroll + 120 * state.speedMult * dt) % 240;
    const p = state.player;
    p.animTime += dt;
    if (p.dodgeCooldown > 0)
        p.dodgeCooldown = Math.max(0, p.dodgeCooldown - dt);
    if (p.ultCooldown > 0)
        p.ultCooldown = Math.max(0, p.ultCooldown - dt);
    if (p.hurtInvulnTimer > 0)
        p.hurtInvulnTimer = Math.max(0, p.hurtInvulnTimer - dt);
    if (p.attackTimer > 0) {
        p.attackTimer = Math.max(0, p.attackTimer - dt);
        if (p.attackTimer <= 0)
            p.attackType = null;
    }
    if (p.stance === "stunned") {
        p.stunTimer -= dt;
        if (p.stunTimer <= 0)
            p.stance = p.crouchHeld ? "crouching" : "standing";
    }
    else if (p.stance === "dodging") {
        p.dodgeTimer -= dt;
        p.x += (PLAYER_DODGE_X - p.x) * Math.min(1, dt * 18);
        if (p.dodgeTimer <= 0)
            p.stance = p.crouchHeld ? "crouching" : "standing";
    }
    else {
        p.x += (PLAYER_BASE_X - p.x) * Math.min(1, dt * 14);
    }
    if (p.stance === "jumping") {
        p.vy += 2450 * dt;
        p.y += p.vy * dt;
        if (p.y >= GROUND_Y) {
            p.y = GROUND_Y;
            p.vy = 0;
            p.stance = p.crouchHeld ? "crouching" : "standing";
        }
    }
    state.spawnTimer -= dt;
    if (state.spawnTimer <= 0)
        spawnNextObject();
    for (let i = state.objects.length - 1; i >= 0; i--) {
        const o = state.objects[i];
        o.age += dt;
        o.x += o.vx * dt;
        if (o.reflected) {
            o.y += o.vy * dt;
            o.rot += dt * 16;
        }
        else if (o.trajectory === "parabolic") {
            const progress = Math.max(0, Math.min(1, (SPAWN_X - o.x) / (SPAWN_X - PLAYER_BASE_X)));
            o.y = o.baseY - Math.sin(progress * Math.PI) * 110;
            o.rot -= dt * 5;
        }
        else if (o.trajectory === "bouncing") {
            o.y = o.baseY - Math.abs(Math.sin(o.age * 5.2)) * 85;
            o.rot -= dt * 7;
        }
        else {
            o.rot -= dt * 3.5;
        }
        if (o.reflected) {
            for (let j = state.objects.length - 1; j >= 0; j--) {
                if (i === j)
                    continue;
                const other = state.objects[j];
                if (other.reflected)
                    continue;
                const dist = Math.hypot(o.x - other.x, o.y - other.y);
                if (dist < o.radius + other.radius + 14) {
                    o.chainCount++;
                    physicAudio.playSFX("chain", 0.95 + o.chainCount * 0.14);
                    spawnFragments(other.x, other.y, getWeaknessColor(other.weakness, other.armorBroken), 11, true);
                    registerChain(o.chainCount, other.baseScore);
                    addFloatingText(other.x, other.y - 40, `${o.chainCount} CHAIN!`, "#38f0ff", 1.2);
                    triggerCameraImpact(0.5);
                    state.objects.splice(j, 1);
                    if (j < i)
                        i--;
                }
            }
            if (o.x > W + 140)
                state.objects.splice(i, 1);
            continue;
        }
        const dx = Math.abs(o.x - p.x);
        const playerCenterY = p.stance === "crouching" ? p.y - 52 : p.y - 125;
        const playerHalfH = p.stance === "crouching" ? 48 : 88;
        const dy = Math.abs(o.y - playerCenterY);
        if (dx < 46 && dy < playerHalfH + o.radius * 0.55) {
            if (p.stance === "dodging") {
                if (!o.dodgedChecked) {
                    o.dodgedChecked = true;
                    state.combo++;
                    if (state.combo > state.maxCombo)
                        state.maxCombo = state.combo;
                    state.score += 250;
                    if (state.score > state.bestScore)
                        state.bestScore = state.score;
                    addFever(13.0);
                    showBanner("⚡ JUST DODGE! 아슬아슬 회피 (+250)", "#59ffd9", 1.0);
                    addFloatingText(p.x + 20, p.y - 170, "JUST DODGE!", "#59ffd9", 1.2);
                }
            }
            else {
                const reason = o.weakness === "hazard" ? "보라 가시 기뢰 충돌!" : "날아오는 물체에 피격!";
                applyDamage(1, reason);
                spawnFragments(o.x, o.y, getWeaknessColor(o.weakness, o.armorBroken), 8, false);
                state.objects.splice(i, 1);
                continue;
            }
        }
        else if (!o.dodgedChecked && o.weakness === "hazard" && o.x < p.x - 45) {
            o.dodgedChecked = true;
            state.combo++;
            if (state.combo > state.maxCombo)
                state.maxCombo = state.combo;
            state.score += 250;
            addFever(10.0);
            addFloatingText(p.x + 20, p.y - 160, "NICE EVADE! +250", "#59ffd9", 1.05);
        }
        if (o.x < -120)
            state.objects.splice(i, 1);
    }
    checkInteractiveTutorial();
    tickAutoDemo();
}
// =========================================================================
// 프로시저럴 2D 아케이드 렌더러 (셀쉐이딩 캐릭터, 5종 물체, 하단/상단 타격 궤적)
// =========================================================================
function drawFlyingObject(o) {
    const color = getWeaknessColor(o.weakness, o.armorBroken);
    ctx.save();
    ctx.translate(o.x, o.y);
    ctx.beginPath();
    ctx.arc(0, 0, o.radius + 9, 0, Math.PI * 2);
    ctx.fillStyle = `${color}38`;
    ctx.fill();
    ctx.rotate(o.rot);
    if (o.weakness === "punch") {
        const s = o.radius * 1.7;
        ctx.fillStyle = "#c93822";
        ctx.fillRect(-s / 2, -s / 2, s, s);
        ctx.strokeStyle = "#2b0c06";
        ctx.lineWidth = 4;
        ctx.strokeRect(-s / 2, -s / 2, s, s);
        ctx.strokeStyle = "#ff9966";
        ctx.beginPath();
        ctx.moveTo(-s / 2, -s / 2);
        ctx.lineTo(s / 2, s / 2);
        ctx.moveTo(s / 2, -s / 2);
        ctx.lineTo(-s / 2, s / 2);
        ctx.stroke();
    }
    else if (o.weakness === "kick") {
        const r = o.radius;
        ctx.fillStyle = "#1685d9";
        drawRoundedRect(ctx, -r, -r * 0.85, r * 2, r * 1.7, 10);
        ctx.fill();
        ctx.lineWidth = 4;
        ctx.strokeStyle = "#082947";
        ctx.stroke();
        ctx.fillStyle = "#8ce4ff";
        ctx.fillRect(-r + 4, -6, r * 2 - 8, 12);
    }
    else if (o.weakness === "free") {
        const r = o.radius * 1.1;
        ctx.beginPath();
        ctx.moveTo(0, -r);
        ctx.lineTo(r * 0.8, 0);
        ctx.lineTo(0, r);
        ctx.lineTo(-r * 0.8, 0);
        ctx.closePath();
        ctx.fillStyle = "#ffd924";
        ctx.fill();
        ctx.lineWidth = 4;
        ctx.strokeStyle = "#5c3d00";
        ctx.stroke();
    }
    else if (o.weakness === "boss") {
        const r = o.radius;
        ctx.fillStyle = o.armorBroken ? "#18a8ff" : "#d94e14";
        ctx.beginPath();
        ctx.arc(0, 0, r, 0, Math.PI * 2);
        ctx.fill();
        ctx.lineWidth = 5;
        ctx.strokeStyle = o.armorBroken ? "#aef0ff" : "#ffe052";
        ctx.stroke();
        ctx.fillStyle = "#fff";
        ctx.font = "900 16px sans-serif";
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        ctx.fillText(o.armorBroken ? "K!" : "J→K", 0, 0);
    }
    else {
        const r = o.radius;
        ctx.fillStyle = "#8e1cb8";
        ctx.beginPath();
        for (let k = 0; k < 16; k++) {
            const ang = (k / 16) * Math.PI * 2;
            const rad = k % 2 === 0 ? r * 1.22 : r * 0.72;
            const px = Math.cos(ang) * rad;
            const py = Math.sin(ang) * rad;
            if (k === 0)
                ctx.moveTo(px, py);
            else
                ctx.lineTo(px, py);
        }
        ctx.closePath();
        ctx.fill();
        ctx.lineWidth = 3.5;
        ctx.strokeStyle = "#ff9eff";
        ctx.stroke();
    }
    ctx.restore();
}
function drawPlayer() {
    const p = state.player;
    const isCrouch = p.stance === "crouching";
    const isJump = p.stance === "jumping";
    const isDodge = p.stance === "dodging";
    const isStun = p.stance === "stunned";
    const isPunch = p.attackType === "punch";
    const isKick = p.attackType === "kick";
    ctx.save();
    ctx.translate(p.x, p.y);
    if (p.hurtInvulnTimer > 0 && Math.floor(p.hurtInvulnTimer * 20) % 2 === 0) {
        ctx.globalAlpha = 0.5;
    }
    if (isDodge || state.feverActive) {
        ctx.beginPath();
        ctx.ellipse(0, isCrouch ? -55 : -100, 62, isCrouch ? 58 : 105, 0, 0, Math.PI * 2);
        ctx.fillStyle = state.feverActive ? "rgba(255, 224, 52, 0.22)" : "rgba(77, 255, 220, 0.26)";
        ctx.fill();
    }
    const bob = isJump || isCrouch ? 0 : Math.sin(p.animTime * 16) * 5;
    const hipY = isCrouch ? -42 : -82 + bob;
    const shoulderY = isCrouch ? -88 : -148 + bob;
    const headY = isCrouch ? -116 : -178 + bob;
    ctx.lineCap = "round";
    ctx.lineWidth = 17;
    ctx.strokeStyle = "#1f2c4a";
    if (isKick && isCrouch) {
        ctx.beginPath();
        ctx.moveTo(-10, hipY);
        ctx.lineTo(-26, -12);
        ctx.stroke();
        ctx.strokeStyle = "#38d9ff";
        ctx.beginPath();
        ctx.moveTo(8, hipY);
        ctx.lineTo(106, -14);
        ctx.stroke();
    }
    else if (isKick) {
        ctx.beginPath();
        ctx.moveTo(-8, hipY);
        ctx.lineTo(-14, -10);
        ctx.stroke();
        ctx.strokeStyle = "#38d9ff";
        ctx.beginPath();
        ctx.moveTo(10, hipY);
        ctx.lineTo(104, isJump ? -145 : -120);
        ctx.stroke();
    }
    else {
        const stride = isCrouch ? 12 : Math.sin(p.animTime * 16) * 26;
        ctx.beginPath();
        ctx.moveTo(-8, hipY);
        ctx.lineTo(-12 - stride, -10);
        ctx.stroke();
        ctx.beginPath();
        ctx.moveTo(8, hipY);
        ctx.lineTo(14 + stride, -10);
        ctx.stroke();
    }
    ctx.fillStyle = isStun ? "#ff6b6b" : "#f2f6ff";
    ctx.strokeStyle = "#162038";
    ctx.lineWidth = 4;
    drawRoundedRect(ctx, -24, shoulderY, 48, hipY - shoulderY + 14, 10);
    ctx.fill();
    ctx.stroke();
    ctx.fillStyle = "#141824";
    ctx.fillRect(-24, hipY - 8, 48, 12);
    ctx.beginPath();
    ctx.arc(4, headY, 22, 0, Math.PI * 2);
    ctx.fillStyle = "#ffcfb0";
    ctx.fill();
    ctx.strokeStyle = "#162038";
    ctx.lineWidth = 3.5;
    ctx.stroke();
    ctx.fillStyle = "#e82828";
    ctx.fillRect(-18, headY - 12, 44, 9);
    ctx.beginPath();
    ctx.moveTo(-18, headY - 8);
    ctx.lineTo(-48, headY - 2 + Math.sin(p.animTime * 18) * 7);
    ctx.lineWidth = 6;
    ctx.strokeStyle = "#e82828";
    ctx.stroke();
    ctx.lineWidth = 15;
    if (isPunch) {
        const targetY = isCrouch ? -50 : (isJump ? -168 : -132);
        ctx.strokeStyle = "#ff5c38";
        ctx.beginPath();
        ctx.moveTo(12, shoulderY + 14);
        ctx.lineTo(106, targetY);
        ctx.stroke();
        ctx.beginPath();
        ctx.arc(112, targetY, 15, 0, Math.PI * 2);
        ctx.fillStyle = "#ff3b1f";
        ctx.fill();
    }
    else {
        ctx.strokeStyle = "#f2f6ff";
        ctx.beginPath();
        ctx.moveTo(10, shoulderY + 14);
        ctx.lineTo(42, shoulderY + 32);
        ctx.stroke();
    }
    if (p.attackTimer > 0) {
        const slashY = p.attackLane === "low" ? -52 : p.attackLane === "high" ? -215 : -135;
        const alpha = p.attackTimer / 0.22;
        ctx.beginPath();
        ctx.arc(96, slashY, 54, -0.9, 0.9);
        ctx.strokeStyle = p.attackType === "punch"
            ? `rgba(255, 110, 40, ${alpha})`
            : `rgba(55, 220, 255, ${alpha})`;
        ctx.lineWidth = 14 * alpha;
        ctx.stroke();
    }
    ctx.restore();
}
function render() {
    ctx.save();
    if (state.shakeTrauma > 0.01) {
        const mag = state.shakeTrauma * state.shakeTrauma * 14;
        ctx.translate((Math.random() - 0.5) * mag * 2, (Math.random() - 0.5) * mag * 2);
    }
    const grad = ctx.createLinearGradient(0, 0, 0, GROUND_Y);
    if (state.feverActive) {
        grad.addColorStop(0, "#2b1d05");
        grad.addColorStop(1, "#4d2f08");
    }
    else if (state.wave % 3 === 0) {
        grad.addColorStop(0, "#1c0912");
        grad.addColorStop(1, "#35111f");
    }
    else if (state.wave === 2) {
        grad.addColorStop(0, "#140b24");
        grad.addColorStop(1, "#251440");
    }
    else {
        grad.addColorStop(0, "#080f24");
        grad.addColorStop(1, "#132145");
    }
    ctx.fillStyle = grad;
    ctx.fillRect(0, 0, W, GROUND_Y);
    const bColor = state.feverActive ? "rgba(180,130,30,0.28)" : "rgba(42,68,128,0.38)";
    for (let i = -1; i < 9; i++) {
        const bx = i * 240 - state.bgScroll;
        const bh = 210 + ((i + 10) % 3) * 95;
        ctx.fillStyle = bColor;
        ctx.fillRect(bx + 20, GROUND_Y - bh, 165, bh);
        ctx.fillStyle = "rgba(120,210,255,0.12)";
        for (let wy = GROUND_Y - bh + 22; wy < GROUND_Y - 30; wy += 36) {
            for (let wx = bx + 38; wx < bx + 165; wx += 36) {
                ctx.fillRect(wx, wy, 18, 16);
            }
        }
    }
    const laneStyles = [
        { key: "low", color: "rgba(52, 230, 255, 0.22)" },
        { key: "mid", color: "rgba(255, 224, 64, 0.25)" },
        { key: "high", color: "rgba(255, 98, 156, 0.22)" },
    ];
    const activeLane = getActiveLane();
    for (const ls of laneStyles) {
        const ly = LANE_Y[ls.key];
        ctx.fillStyle = ls.color;
        ctx.fillRect(0, ly - 2, W, 4);
        const rx = state.player.x + RETICLE_OFFSET_X;
        const isActive = ls.key === activeLane;
        const r = isActive ? (22 + Math.sin(state.pulseTime * 9) * 3) : 7;
        ctx.beginPath();
        ctx.arc(rx, ly, r, 0, Math.PI * 2);
        ctx.strokeStyle = isActive
            ? (state.feverActive ? "#ffe638" : "#4dffd9")
            : "rgba(170, 195, 235, 0.28)";
        ctx.lineWidth = isActive ? 3.5 : 1.5;
        ctx.stroke();
    }
    ctx.fillStyle = "#141b2e";
    ctx.fillRect(0, GROUND_Y, W, H - GROUND_Y);
    ctx.strokeStyle = "rgba(92, 136, 214, 0.35)";
    ctx.lineWidth = 2;
    for (let x = -state.floorScroll; x < W + 128; x += 128) {
        ctx.beginPath();
        ctx.moveTo(x, GROUND_Y);
        ctx.lineTo(x - 45, H);
        ctx.stroke();
    }
    ctx.fillStyle = state.feverActive ? "#ffd838" : "#6ca0f0";
    ctx.fillRect(0, GROUND_Y - 2, W, 5);
    for (const sw of state.shockwaves) {
        const alpha = sw.life / sw.maxLife;
        ctx.beginPath();
        ctx.arc(sw.x, sw.y, sw.r, 0, Math.PI * 2);
        ctx.strokeStyle = `rgba(72, 240, 255, ${alpha})`;
        ctx.lineWidth = 10 * alpha;
        ctx.stroke();
    }
    for (const o of state.objects)
        drawFlyingObject(o);
    drawPlayer();
    for (const f of state.fragments) {
        const alpha = Math.max(0, Math.min(1, f.life / f.maxLife));
        ctx.save();
        ctx.translate(f.x, f.y);
        ctx.rotate(f.rot);
        ctx.globalAlpha = alpha;
        ctx.fillStyle = f.color;
        ctx.fillRect(-f.size / 2, -f.size / 2, f.size, f.size * 0.72);
        ctx.strokeStyle = "#111";
        ctx.lineWidth = 2;
        ctx.strokeRect(-f.size / 2, -f.size / 2, f.size, f.size * 0.72);
        ctx.restore();
    }
    for (const ft of state.floatingTexts) {
        const alpha = Math.max(0, ft.life / ft.maxLife);
        ctx.save();
        ctx.globalAlpha = alpha;
        ctx.font = `900 ${Math.round(22 * ft.scale)}px "Malgun Gothic", sans-serif`;
        ctx.textAlign = "center";
        ctx.lineWidth = 4;
        ctx.strokeStyle = "rgba(0,0,0,0.9)";
        ctx.strokeText(ft.text, ft.x, ft.y);
        ctx.fillStyle = ft.color;
        ctx.fillText(ft.text, ft.x, ft.y);
        ctx.restore();
    }
    ctx.restore();
}
// =========================================================================
// HUD 동기화
// =========================================================================
const STANCE_LABELS = {
    standing: "STAND (MID LANE)",
    jumping: "JUMPING (HIGH LANE)",
    crouching: "CROUCHING (LOW LANE)",
    dodging: "DODGING (I-FRAME!)",
    stunned: "GUARD STUN!",
};
function refreshHUD() {
    const healing = state.healEffectTimer > 0;
    el.leftHud.classList.toggle("healing", healing);
    el.hpText.classList.toggle("healing", healing);
    el.hpBarFill.classList.toggle("healing", healing);
    let hearts = "";
    for (let i = 0; i < state.maxHp; i++)
        hearts += i < state.hp ? "♥ " : "♡ ";
    el.hpText.textContent = `HP ${hearts}(${state.hp} / ${state.maxHp})${healing ? `  +${state.lastHealAmount} ♥!` : ""}`;
    el.hpBarFill.style.width = `${(state.hp / state.maxHp) * 100}%`;
    if (healing) {
        el.healBadge.classList.remove("hidden");
        el.healBadge.textContent = `+${state.lastHealAmount} ♥ HP 회복!`;
        const progress = 1 - state.healEffectTimer / 1.35;
        el.healBadge.style.transform = `translateY(${-progress * 26}px)`;
        el.healBadge.style.opacity = String(Math.min(1, (1 - progress) * 1.4));
    }
    else {
        el.healBadge.classList.add("hidden");
    }
    const demoPrefix = state.autoDemo ? "[🤖 AI DEMO ON] " : "";
    el.stanceText.textContent = `${demoPrefix}STANCE: ${STANCE_LABELS[state.player.stance]}`;
    const perkLv = Math.max(0, state.wave - 1);
    const bossTag = state.wave >= 3 && state.wave % 3 === 0 ? " [🚨 BOSS WAVE]" : "";
    el.waveText.textContent = `WAVE ${state.wave}${bossTag} | x${state.speedMult.toFixed(2)} | PERK Lv.${perkLv}`;
    el.scoreText.textContent = formatCompactScore(state.score);
    el.bestScoreText.textContent = `BEST ${formatCompactScore(state.bestScore)}`;
    el.comboText.textContent = `COMBO ${state.combo} HIT (MAX ${state.maxCombo})`;
    el.chainText.textContent = `MAX CHAIN ${state.maxChain} • SMASHED ${state.totalSmashed}`;
    el.timeText.textContent = `TIME ${formatPlayTime(state.elapsed)}`;
    if (state.bannerTimer > 0 && state.bannerText) {
        el.feedbackBanner.classList.remove("hidden");
        el.feedbackBanner.textContent = state.bannerText;
        el.feedbackBanner.style.color = state.bannerColor;
        el.feedbackBanner.style.borderColor = state.bannerColor;
    }
    else {
        el.feedbackBanner.classList.add("hidden");
    }
    el.bottomHud.classList.toggle("fever-active", state.feverActive);
    el.feverLabel.textContent = state.feverActive
        ? `★ FEVER TIME ACTIVE! FREE SMASH ALL! (${state.feverTimer.toFixed(1)}s) ★`
        : `FEVER GAUGE: ${Math.round(state.fever)}%`;
    el.feverBarFill.style.width = `${state.fever}%`;
    if (state.paused) {
        el.pauseSummary.textContent =
            `WAVE ${state.wave}  |  SCORE: ${formatCompactScore(state.score)}  |  TIME: ${formatPlayTime(state.elapsed)}\n` +
                `HP: ${state.hp} / ${state.maxHp}  |  COMBO: ${state.combo} (MAX ${state.maxCombo})  |  ` +
                `${state.autoDemo ? "AI 자동 시연 ON" : "직접 조작 플레이"}`;
        el.btnToggleDemo.textContent = state.autoDemo
            ? "🤖 AI AUTO DEMO: ON (클릭하여 수동 조작 전환)"
            : "🤖 AI AUTO DEMO: OFF (클릭하여 AI 자동 시연)";
    }
}
function setPauseMenu(open) {
    if (!state.started)
        return;
    state.paused = open;
    el.pauseModal.classList.toggle("hidden", !open);
    refreshHUD();
}
// =========================================================================
// 입력 바인딩 (키보드 + 마우스 + 터치)
// =========================================================================
window.addEventListener("keydown", (e) => {
    if (!state.started)
        return;
    const code = e.code;
    if (code === "Escape") {
        e.preventDefault();
        setPauseMenu(!state.paused);
        return;
    }
    if (code === "KeyR" && !state.paused) {
        e.preventDefault();
        resetRound();
        return;
    }
    if (code === "Enter" && state.gameOver) {
        e.preventDefault();
        resetRound();
        return;
    }
    if (code === "Tab") {
        e.preventDefault();
        state.autoDemo = !state.autoDemo;
        refreshHUD();
        return;
    }
    if (state.tutorialPaused) {
        if (code === "KeyJ" || code === "KeyZ")
            handleTutorialKey("punch");
        else if (code === "KeyK" || code === "KeyX")
            handleTutorialKey("kick");
        else if (code === "KeyW" || code === "Space" || code === "ArrowUp")
            handleTutorialKey("jump");
        else if (code === "KeyS" || code === "ArrowDown")
            handleTutorialKey("crouch");
        else if (code === "ShiftLeft" || code === "ShiftRight" || code === "KeyA")
            handleTutorialKey("dodge");
        else if (code === "Enter")
            handleTutorialKey("skip");
        return;
    }
    if (e.repeat)
        return;
    if (code === "KeyJ" || code === "KeyZ")
        doAttack("punch");
    else if (code === "KeyK" || code === "KeyX")
        doAttack("kick");
    else if (code === "KeyQ" || code === "KeyL")
        doUltimate();
    else if (code === "KeyW" || code === "Space" || code === "ArrowUp") {
        e.preventDefault();
        doJump();
    }
    else if (code === "KeyS" || code === "ArrowDown")
        setCrouch(true);
    else if (code === "ShiftLeft" || code === "ShiftRight" || code === "KeyA")
        doDodge();
});
window.addEventListener("keyup", (e) => {
    if (e.code === "KeyS" || e.code === "ArrowDown")
        setCrouch(false);
});
canvas.addEventListener("mousedown", (e) => {
    if (!state.started || state.paused || state.gameOver)
        return;
    if (state.tutorialPaused) {
        handleTutorialKey(e.button === 2 ? "kick" : "punch");
        return;
    }
    if (e.button === 0)
        doAttack("punch");
    else if (e.button === 2)
        doAttack("kick");
});
canvas.addEventListener("contextmenu", (e) => e.preventDefault());
getRequiredElement("btn-start-play").addEventListener("click", () => {
    state.started = true;
    state.autoDemo = false;
    el.startOverlay.classList.add("hidden");
    physicAudio.startBGM();
    resetRound();
});
getRequiredElement("btn-start-demo").addEventListener("click", () => {
    state.started = true;
    state.autoDemo = true;
    el.startOverlay.classList.add("hidden");
    physicAudio.startBGM();
    resetRound();
});
getRequiredElement("btn-resume").addEventListener("click", () => setPauseMenu(false));
getRequiredElement("btn-restart").addEventListener("click", () => resetRound());
getRequiredElement("btn-gameover-restart").addEventListener("click", () => resetRound());
el.btnToggleDemo.addEventListener("click", () => {
    state.autoDemo = !state.autoDemo;
    refreshHUD();
});
el.chkTutorial.addEventListener("change", () => persistCareer());
el.chkBgm.addEventListener("change", () => {
    physicAudio.setBGMEnabled(el.chkBgm.checked);
    persistCareer();
});
document.querySelectorAll(".touch-btn").forEach((btn) => {
    const act = btn.dataset.action;
    if (!act)
        return;
    btn.addEventListener("pointerdown", (e) => {
        e.preventDefault();
        if (!state.started)
            return;
        if (act === "pause") {
            setPauseMenu(!state.paused);
            return;
        }
        if (state.tutorialPaused) {
            if (act === "punch" || act === "kick" || act === "jump" || act === "crouch" || act === "dodge") {
                handleTutorialKey(act);
            }
            return;
        }
        if (act === "punch")
            doAttack("punch");
        else if (act === "kick")
            doAttack("kick");
        else if (act === "jump")
            doJump();
        else if (act === "crouch")
            setCrouch(true);
        else if (act === "dodge")
            doDodge();
        else if (act === "ult")
            doUltimate();
    });
    if (act === "crouch") {
        btn.addEventListener("pointerup", () => setCrouch(false));
        btn.addEventListener("pointerleave", () => setCrouch(false));
    }
});
// 메인 60fps 루프
let lastTs = performance.now();
function loop(now) {
    const dt = Math.min(0.05, (now - lastTs) / 1000);
    lastTs = now;
    update(dt);
    render();
    refreshHUD();
    requestAnimationFrame(loop);
}
requestAnimationFrame(loop);
//# sourceMappingURL=game.js.map