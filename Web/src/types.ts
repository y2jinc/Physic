/**
 * Physic Smasher Web Edition — Core TypeScript Domain Types
 */

export type Lane = "high" | "mid" | "low";

export type Stance = "standing" | "jumping" | "crouching" | "dodging" | "stunned";

export type AttackType = "punch" | "kick";

export type WeaknessType = "punch" | "kick" | "free" | "hazard" | "boss";

export type TrajectoryType = "linear" | "parabolic" | "bouncing";

export type JudgementType = "PERFECT" | "GREAT" | "GOOD";

export type SfxType =
  | "swing"
  | "punch"
  | "kick"
  | "chain"
  | "armor"
  | "ult"
  | "jump"
  | "dodge"
  | "stun"
  | "hurt"
  | "fever";

export type TutorialAction =
  | "punch"
  | "kick"
  | "jump"
  | "crouch"
  | "dodge"
  | "skip";

export type TouchAction =
  | "jump"
  | "crouch"
  | "dodge"
  | "punch"
  | "kick"
  | "ult"
  | "pause";

export interface CareerData {
  bestScore: number;
  bestCombo: number;
  bestChain: number;
  totalSmashed: number;
  tutorialEnabled: boolean;
  bgmEnabled: boolean;
}

export interface PlayerState {
  x: number;
  y: number;
  vy: number;
  stance: Stance;
  crouchHeld: boolean;
  dodgeTimer: number;
  dodgeCooldown: number;
  stunTimer: number;
  hurtInvulnTimer: number;
  attackType: AttackType | null;
  attackTimer: number;
  attackLane: Lane;
  ultCooldown: number;
  animTime: number;
}

export interface FlyingObject {
  x: number;
  y: number;
  baseY: number;
  vx: number;
  vy: number;
  lane: Lane;
  weakness: WeaknessType;
  armorBroken: boolean;
  trajectory: TrajectoryType;
  reflected: boolean;
  chainCount: number;
  dodgedChecked: boolean;
  radius: number;
  rot: number;
  baseScore: number;
  age: number;
}

export interface Fragment {
  x: number;
  y: number;
  vx: number;
  vy: number;
  rot: number;
  vrot: number;
  size: number;
  color: string;
  life: number;
  maxLife: number;
}

export interface FloatingText {
  x: number;
  y: number;
  vy: number;
  text: string;
  color: string;
  scale: number;
  life: number;
  maxLife: number;
}

export interface Shockwave {
  x: number;
  y: number;
  r: number;
  maxR: number;
  life: number;
  maxLife: number;
}

export interface ActiveTutorial {
  weakness: WeaknessType;
  lane: Lane;
}

export interface GameState {
  started: boolean;
  paused: boolean;
  tutorialPaused: boolean;
  activeTutorial: ActiveTutorial | null;
  shownTutorials: Set<WeaknessType>;
  gameOver: boolean;
  autoDemo: boolean;

  score: number;
  combo: number;
  maxCombo: number;
  maxChain: number;
  totalSmashed: number;
  bestScore: number;

  hp: number;
  maxHp: number;
  healEffectTimer: number;
  lastHealAmount: number;

  fever: number;
  feverActive: boolean;
  feverTimer: number;
  feverDuration: number;

  elapsed: number;
  wave: number;
  speedMult: number;
  reachMult: number;
  feverGainMult: number;
  chainScoreMult: number;

  bannerText: string;
  bannerColor: string;
  bannerTimer: number;

  shakeTrauma: number;
  hitStopTimer: number;
  floorScroll: number;
  bgScroll: number;
  pulseTime: number;

  spawnTimer: number;
  patternCounter: number;

  player: PlayerState;
  objects: FlyingObject[];
  fragments: Fragment[];
  floatingTexts: FloatingText[];
  shockwaves: Shockwave[];
}

export interface HudElements {
  leftHud: HTMLElement;
  hpText: HTMLElement;
  hpBarFill: HTMLElement;
  healBadge: HTMLElement;
  stanceText: HTMLElement;
  waveText: HTMLElement;
  feedbackBanner: HTMLElement;
  scoreText: HTMLElement;
  bestScoreText: HTMLElement;
  comboText: HTMLElement;
  chainText: HTMLElement;
  timeText: HTMLElement;
  tutorialPopup: HTMLElement;
  tutorialTitle: HTMLElement;
  tutorialPrompt: HTMLElement;
  bottomHud: HTMLElement;
  feverLabel: HTMLElement;
  feverBarFill: HTMLElement;
  gameoverModal: HTMLElement;
  gameoverSummary: HTMLElement;
  pauseModal: HTMLElement;
  pauseSummary: HTMLElement;
  btnToggleDemo: HTMLButtonElement;
  chkTutorial: HTMLInputElement;
  chkBgm: HTMLInputElement;
  startOverlay: HTMLElement;
}
