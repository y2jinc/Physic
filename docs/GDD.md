# Project: Physic Smasher (가제) — 게임 기획서 (GDD)

> [!NOTE]
> 본 문서는 **Unreal Engine 5 (Paper2D + Gameplay Ability System(GAS) + C++ & Blueprint 혼합)** 기반으로 개발하는 **2D 횡스크롤 물리 격파 런 액션 게임**의 실전 기획 및 시스템 설계서입니다.

---

## 1. 게임 개요 (Game Overview)

| 항목 | 내용 |
| :--- | :--- |
| **프로젝트명** | **Physic Smasher (가제: 피직스 스매셔)** |
| **장르** | 2D 횡스크롤 리듬/순발력 물리 격파 액션 (Side-Scrolling Physics Action Runner) |
| **플랫폼 / 조작** | PC (키보드 & 마우스 조작 — Unreal Input + Gameplay Ability System) |
| **엔진 및 기술 스택** | Unreal Engine 5 / **Paper2D** / **Gameplay Ability System (GAS)** / C++ (코어 어빌리티·물리·풀링) + Blueprint/UMG |
| **핵심 컨셉** | **"상·중·하로 날아오는 물건을 순간 판단하여 주먹 어빌리티로 박살 내거나, 발차기 어빌리티로 걷어차 뒤쪽 물건까지 연쇄 폭파시키는 호쾌한 2D 물리 타격 액션"** |

---

## 2. 핵심 게임플레이 & 코어 루프 (Core Gameplay Loop)

캐릭터는 화면 좌측(`X = -460`)에서 우측을 향해 달리는 연출을 취하며, 배경이 우측에서 좌측으로 스크롤됩니다. 화면 우측 밖(`X = +980`)에서 **상(High, `Z=290`) · 중(Mid, `Z=175`) · 하(Low, `Z=65`)** 3개의 고도로 다양한 물건들이 날아옵니다.

```mermaid
flowchart LR
    A["오브젝트 스폰 및 접근<br/>(상/중/하 고도 + 주먹/발/위험 속성)"] --> B["플레이어 순간 판단<br/>(고도 파악 & 약점 속성 식별)"]
    B --> C["GAS 이동/자세 어빌리티 발동<br/>(GA_Jump / 기본 / GA_Crouch / GA_Dodge)"]
    C --> D{"GAS 공격 or 회피 어빌리티"}
    D -- "GA_PhysicPunch 적중" --> E["물리 파편화 (Shatter)<br/>조각들이 물리 엔진으로 사방에 튐"]
    D -- "GA_PhysicKick 적중" --> F["물리 반사 사출 (Kick Reflection)<br/>날아간 물건이 뒤쪽 물건들을 연쇄 격파"]
    D -- "GA_PhysicDodge 성공" --> G["아슬아슬 회피 보너스<br/>(GE_FeverGain 적용 / 점수)"]
    D -- "오판정 / 피격" --> H["GE_PhysicStun (State.Debuff.Stunned)<br/>또는 GE_PhysicDamage (체력 차감)"]
    E & F & G --> I["콤보 & AttributeSet(FeverGauge) 상승<br/>100% 도달 시 GE_PhysicFeverState 발동"]
```

### 2.1 화면 및 레인(고도) 구성
* **캐릭터 위치**: 화면 좌측 `X = -460` 기준선, `230x230 UU` 크기로 확대되어 캐릭터의 신체 부위가 3단 고도와 1:1로 대응됩니다.
* **3단 고도 라인 (Flight Lanes) & 반응형 타격 조준점 (`LaneTargetReticles`)**:
  * **상단 (High Lane, `Z = 290`)**: 서 있을 때는 캐릭터 머리 위로 지나가며, **점프 어빌리티(`UGA_PhysicJump`)** 상태에서 정면 타격 조준점이 상단으로 이동하여 타격 가능.
  * **중단 (Mid Lane, `Z = 175`)**: 캐릭터 가슴/주먹 고도. **기본 서 있는 상태(`State.Stance.Standing`)**에서 정면 타격 조준점이 위치하며 즉시 타격 가능, **숙이기(`UGA_PhysicCrouch`)**로 회피 가능.
  * **하단 (Low Lane, `Z = 65`)**: 캐릭터 다리/바닥 고도. **점프(`UGA_PhysicJump`)**로 뛰어넘어 회피하거나, **숙이기(`UGA_PhysicCrouch`)** 상태에서 타격 조준점이 하단으로 이동하여 집중 타격 가능.

---

## 3. 조작 체계 및 액션 설계 (Controls & Action System)

PC 키보드 및 마우스 기준 직관적인 **왼손(자세/고도/회피 어빌리티) + 오른손(주먹/발 타격 어빌리티)** 조작계를 채택합니다.

### 3.1 키보드 매핑 & GAS 어빌리티 연동

| 구분 | 입력 키 (기본 / 대체) | 액션명 | 발동 Gameplay Ability & 부여 Gameplay Tag |
| :---: | :---: | :--- | :--- |
| **자세/고도** | `W` / `Space` / `↑` | **점프 (Jump)** | `UGA_PhysicJump` (`Ability.Movement.Jump` / `State.Stance.Jumping`) |
| **자세/고도** | `S` / `↓` | **숙이기 (Crouch)** | `UGA_PhysicCrouch` (`Ability.Movement.Crouch` / `State.Stance.Crouching`) |
| **회피** | `Shift` / `A` / `←` | **회피 (Dodge)** | `UGA_PhysicDodge` (`Ability.Movement.Dodge` / `State.Dodging.Invincible`) |
| **공격 1** | `J` / `Z` / `마우스 좌클릭` | **주먹 (Punch)** | `UGA_PhysicPunch` (`Ability.Action.Punch`) — `[주먹 약점]` 즉시 파편화 분쇄 & `[복합 장갑]` 1타 외피 파쇄 |
| **공격 2** | `K` / `X` / `마우스 우클릭` | **발차기 (Kick)** | `UGA_PhysicKick` (`Ability.Action.Kick`) — `[발 약점]` & `[노출된 코어]` 우측 반사 사출 및 연쇄 폭파 |
| **필살기** | `Q` / `L` / `마우스 휠클릭` | **충격파 필살기 (Shockwave Ult)** | `UGA_PhysicShockwaveUlt` (`Ability.Action.Ultimate`) — 피버 50% 소모(피버 중 무료), 화면 전체 위협물 일제 반사·분쇄 |

### 3.2 주먹(Punch) vs 발(Kick) 약점 매칭 및 2단 복합 장갑 시스템

날아오는 모든 파괴 가능 오브젝트는 직관적인 **시각적 코드(색상 테두리/재질)**로 약점이 구분됩니다.

| 구분 | 주먹 약점 (`PunchOnly`) | 발차기 약점 (`KickOnly`) | 2단 복합 장갑 보스 (`BossArmored`) | 파괴 불가 / 위험물 (`Hazard`) |
| :--- | :--- | :--- | :--- | :--- |
| **시각적 힌트** | **붉은색/주황색 외곽선** & 나무 상자 재질 | **푸른색/청록색 외곽선** & 묵직한 철제 드럼통 | **붉은/황금 외피 + 내부 푸른 코어** | **보라색/검은색 경고 이펙트** & 가시 철퇴 |
| **정답 타격 시** | **산산조각 파편화(Shatter)**<br/>수많은 물리 조각으로 갈라지며 사방으로 튐 | **물리 반사 사출(Kick Launch)**<br/>강한 임펄스를 받아 우측으로 날아가 뒤의 물체들을 연쇄 폭파 | **1타 주먹(`J`)**: 외피 장갑 파쇄 후 `+235 UU` 넉백 및 푸른 코어 노출<br/>**2타 발차기(`K`)**: 노출된 코어를 특대형 볼링 투사체로 반사 사출! | 일반 타격 불가 — **점프 / 숙이기 / 회피(Dodge)** 또는 **충격파 필살기(`Q`/`L`)**로 격파 |
| **오판정 시 (Mismatch)** | 발로 찰 경우: 불완전 튕김 + `UGE_PhysicStun` 경직 및 콤보 상실 | 주먹으로 칠 경우: **손이 튕겨 나가며 `UGE_PhysicStun` (`State.Debuff.Stunned`) 경직** 발생! | 외피가 남은 상태에서 발로 찰 경우: 장갑에 튕기며 `UGE_PhysicStun` 경직 발생! | 주먹/발로 건드릴 경우: 즉시 폭발 + `UGE_PhysicDamage` & `UGE_PhysicStun` 적용 |

---

## 4. 물리(Physics) 기믹 상세 설계 (`Physic` 코어)

프로젝트의 핵심 정체성인 **2D 물리 연출**을 극대화하기 위해 다음 물리 시스템을 구현합니다.

```mermaid
sequenceDiagram
    participant Player as 플레이어 (ASC + Character)
    participant Ability as UGA_PhysicKick
    participant ObjA as 앞선 물체 (Kick 약점 / 장갑 해제 코어)
    participant ObjB as 뒤따르는 물체들 (상/중/하)
    participant Pool as 파편 풀 (Fragment Pool)

    ObjA->>Player: 우측에서 중단(Mid)으로 날아옴
    Player->>Ability: TryActivateAbilityByClass(UGA_PhysicKick)
    Ability->>ObjA: 발차기(Kick) 히트 판정 적중!
    Note over Player,ObjA: Hit Stop (0.065초) + 카메라 쉐이크 + GE_FeverGain 적용
    ObjA->>ObjA: bIsReflected = true<br/>자세별 탄도(직선/대각선 어퍼킥/공중 급강하 바운스킥) Impulse & 회전력 부여
    ObjA->>ObjB: 고속으로 날아가 뒤따르던 물체들과 물리 충돌!
    ObjB->>Pool: 연쇄 파괴(Chain Shatter) 트리거!
    Pool-->>ObjB: 다수의 2D 물리 파편 스폰 & 사방으로 비산
    ObjB-->>Player: 연쇄 격파 보너스 점수 + GE_FeverGain 대량 획득 + 피치 상승 폭발음
```

### 4.1 2D 물리 평면 구속 (2D Planar Constraint)
* 언리얼 엔진의 Chaos Physics를 사용하되, 모든 물리 액터(`AFlyingObjectBase`, 파편 액터)의 BodyInstance에 **`Lock Axis: Y축 이동 고정, X/Z축 회전 고정 (Y축 회전만 허용)`**을 강제합니다.
* 이를 통해 2D 스프라이트들이 3D 깊이(Y축)로 이탈하지 않고 완벽한 2D 평면(X-Z 평면) 위에서 충돌, 반사, 회전을 수행합니다.

### 4.2 주먹 타격 (`UGA_PhysicPunch`) & 어퍼컷 파편화 (Sprite Shatter & Uppercut)
* 주먹 어빌리티로 `[Punch 약점]` 물체를 타격하면 원본 액터는 풀로 반환되고, 즉시 해당 위치에 **4~16개의 조각 스프라이트(Fragments)**가 스폰됩니다.
* **숙이기(`S`) + 주먹(`J`) 어퍼컷**: 하단 자세에서 주먹 타격 시 파편들이 상단 대각선으로 강하게 솟구쳐 오르는 어퍼컷 물리 궤적을 그립니다.
* 파편들은 바닥(`Z = 0`)과 통통 튀며(Restitution/Bounciness) 수명이 다하면 `UFragmentPoolSubsystem`으로 자동 회수됩니다.

### 4.3 발차기 타격 (`UGA_PhysicKick`): 자세별 입체 반사 탄도 & 연쇄 충돌 (Stance-Combo Kick Trajectories)
* 발차기 어빌리티로 `[Kick 약점]` 또는 외피가 깨진 `[BossArmored]` 물체를 타격하면 캐릭터의 현재 자세(Stance)에 따라 3가지 물리 반사 궤적으로 사출됩니다:
  1. **기본 서서 발차기 (`Standing + K`)**: 수평 직선 강슛으로 해당 고도 레인의 뒤쪽 물체들을 일직선 볼링 스트라이크로 쓸어버립니다.
  2. **숙여 대각선 어퍼킥 (`Crouching + K`)**: 하단 물체를 우측 상단 대각선(`VZ = +440`)으로 띄워 보내 하단→중단→상단 레인의 뒤쪽 물체들을 대각선으로 관통 격파합니다.
  3. **공중 급강하 바운스킥 (`Jumping + K`)**: 상단 물체를 바닥을 향해 강하게 내리꽂아(`VZ = -640`) 지면에서 튕겨 오르며 상·중·하 전 고도를 입체적으로 휩씁니다.
* **연쇄 판정 (Chain Reaction)**:
  * 발에 차여 날아가는 물체(`bIsReflected = true`)는 속성(주먹/발/위험물/복합장갑)을 불문하고 **부딪히는 모든 뒤쪽 물체를 무조건 파편화 폭파**시킵니다!

---

## 5. 언리얼 게임플레이 어빌리티 시스템 (GAS) & C++ 아키텍처

캐릭터의 모든 액션(주먹, 발차기, 충격파 필살기, 점프, 숙이기, 회피), 상태 이상(가드 경직, 무적, 피버 타임), 그리고 수치(체력, 피버 게이지)는 **Unreal Gameplay Ability System (`GameplayAbilities`, `GameplayTags`, `GameplayTasks`)** 기반으로 설계 및 구동됩니다.

```mermaid
classDiagram
    class APhysicPlayerCharacter {
        +IAbilitySystemInterface 구현
        +UPhysicAbilitySystemComponent* AbilitySystemComp
        +UPhysicAttributeSet* AttributeSet
        +GetAbilitySystemComponent()
        +ActivateAbilityByTag(FGameplayTag)
    }

    class UPhysicAbilitySystemComponent {
        +StartupAbilities 6종 부여 및 관리
        +GameplayTag 기반 상태/차단 제어
    }

    class UPhysicAttributeSet {
        +FGameplayAttributeData Health
        +FGameplayAttributeData MaxHealth
        +FGameplayAttributeData FeverGauge
        +FGameplayAttributeData MaxFeverGauge
        +PostGameplayEffectExecute()
    }

    class UPhysicGameplayAbility {
        <<abstract>>
        +ActivationBlockedTags (State.Debuff.Stunned)
    }

    class UGA_PhysicPunch {
        +AbilityTags: Ability.Action.Punch
    }

    class UGA_PhysicKick {
        +AbilityTags: Ability.Action.Kick
    }

    class UGA_PhysicShockwaveUlt {
        +AbilityTags: Ability.Action.Ultimate
        +ActivationBlockedTags: Cooldown.Action.Ultimate
    }

    class UGA_PhysicJump {
        +AbilityTags: Ability.Movement.Jump
    }

    class UGA_PhysicCrouch {
        +AbilityTags: Ability.Movement.Crouch
    }

    class UGA_PhysicDodge {
        +AbilityTags: Ability.Movement.Dodge
        +ActivationOwnedTags: State.Dodging.Invincible
    }

    APhysicPlayerCharacter *-- UPhysicAbilitySystemComponent
    APhysicPlayerCharacter *-- UPhysicAttributeSet
    UPhysicAbilitySystemComponent --> UPhysicGameplayAbility : Grants & Activates
    UPhysicGameplayAbility <|-- UGA_PhysicPunch
    UPhysicGameplayAbility <|-- UGA_PhysicKick
    UPhysicGameplayAbility <|-- UGA_PhysicShockwaveUlt
    UPhysicGameplayAbility <|-- UGA_PhysicJump
    UPhysicGameplayAbility <|-- UGA_PhysicCrouch
    UPhysicGameplayAbility <|-- UGA_PhysicDodge
```

### 5.1 GAS 핵심 구성 요소 (`Source/Physic/`)

1. **Native Gameplay Tags (`PhysicGameplayTags.h / .cpp`)**
   * `Ability.Action.Punch`: 주먹 파편 격파 어빌리티 태그
   * `Ability.Action.Kick`: 발차기 물리 반사 어빌리티 태그
   * `Ability.Action.Ultimate`: 충격파 필살기 어빌리티 태그
   * `Ability.Movement.Jump`: 상단 도약 점프 어빌리티 태그
   * `Ability.Movement.Crouch`: 하단 숙이기 어빌리티 태그
   * `Ability.Movement.Dodge`: 백스텝 회피 어빌리티 태그
   * `State.Stance.Standing` / `State.Stance.Jumping` / `State.Stance.Crouching`: 현재 고도 자세 상태 태그
   * `State.Dodging.Invincible`: 회피 중 무적(I-Frame) 판정 태그
   * `State.Debuff.Stunned`: 약점 불일치(Mismatch) 또는 위험물 폭발 시 부여되는 가드 경직 디버프 태그 (모든 공격·이동 어빌리티의 `ActivationBlockedTags`로 등록되어 경직 중 행동 자동 차단)
   * `State.Buff.Fever`: 피버 타임(7초간 만능 타격) 활성 버프 태그
   * `Cooldown.Movement.Dodge` / `Cooldown.Action.Ultimate`: 회피 및 충격파 필살기 재사용 대기시간 태그
   * `GameplayCue.Physic.HitImpact` / `ChainExplosion` / `ArmorCrack` / `ShockwaveUlt`: 타격·연쇄 폭발·장갑 파쇄·필살기 시 발동하는 GAS GameplayCue 태그

2. **Attribute Set (`UPhysicAttributeSet`)**
   * `Health` / `MaxHealth`: 플레이어 현재 체력 및 최대 체력 (`0 ~ 5`)
   * `FeverGauge` / `MaxFeverGauge`: 피버 게이지 (`0.0 ~ 100.0`). `100.0` 도달 시 자동으로 `UGE_PhysicFeverState`를 발동하여 `State.Buff.Fever` 태그 부여.

3. **Gameplay Abilities (`UPhysicGameplayAbility` 파생 클래스 6종)**
   * `UGA_PhysicPunch`: `State.Debuff.Stunned`가 없을 때 발동. 전방 스윗스팟 내 오브젝트에 `EAttackType::Punch` 판정 수행.
   * `UGA_PhysicKick`: `State.Debuff.Stunned`가 없을 때 발동. 전방 스윗스팟 내 오브젝트에 `EAttackType::Kick` 반사 판정 수행.
   * `UGA_PhysicShockwaveUlt`: 피버 게이지 50% 이상(또는 `State.Buff.Fever` 활성 중 무료)일 때 발동 가능. 화면 내 모든 비행 물체를 일제히 반사 사출 및 파편 폭파시키는 광역 충격파 어빌리티.
   * `UGA_PhysicJump`: 지상에서 발동 시 상단(`High`) 고도로 도약하며 `State.Stance.Jumping` 태그 부여.
   * `UGA_PhysicCrouch`: 발동 시 `State.Stance.Crouching` 태그 부여 및 하단(`Low`) 자세 전환(공중에서는 급강하 Fast Fall 수행).
   * `UGA_PhysicDodge`: `Cooldown.Movement.Dodge`가 없을 때 발동. `0.36초`간 `State.Dodging.Invincible` 태그를 부여하고 후방 백스텝 수행.

4. **Gameplay Effects (`UGameplayEffect` 파생 클래스 4종)**
   * `UGE_PhysicDamage`: 피격 시 `Health` 어트리뷰트를 차감하고, 보스 2단 격파 성공 시 체력을 `+1` 회복시키는 Instant GameplayEffect.
   * `UGE_PhysicFeverGain`: 타격 적중, 볼링 연쇄 격파, 저스트 회피, 필살기 소모 시 `FeverGauge` 어트리뷰트를 증감시키는 Instant GameplayEffect.
   * `UGE_PhysicStun`: 오판정(약점 불일치) 또는 위험물 타격 시 `State.Debuff.Stunned` 태그를 부여하는 Duration GameplayEffect.
   * `UGE_PhysicFeverState`: 피버 모드 돌입 시 `State.Buff.Fever` 태그를 7초간 부여하는 Duration GameplayEffect.

### 5.2 전체 C++ 클래스 목록 (`Source/Physic/`)

| 클래스명 | 부모 클래스 | 주요 역할 |
| :--- | :--- | :--- |
| `UPhysicAbilitySystemComponent` | `UAbilitySystemComponent` | 캐릭터 어빌리티 6종 부여·활성화, GameplayEffect 적용, `TriggerPhysicGameplayCue` 실행 |
| `UPhysicAttributeSet` | `UAttributeSet` | `Health`, `MaxHealth`, `FeverGauge`, `MaxFeverGauge` 어트리뷰트 및 클램핑/피버 트리거 관리 |
| `UPhysicGameplayAbility` 외 6종 | `UGameplayAbility` | `UGA_PhysicPunch`, `UGA_PhysicKick`, `UGA_PhysicShockwaveUlt`, `UGA_PhysicJump`, `UGA_PhysicCrouch`, `UGA_PhysicDodge` 구현 |
| `UGE_PhysicDamage` 외 3종 | `UGameplayEffect` | 데미지/체력회복, 피버 증감, 가드 경직(`Stun`), 피버 버프(`Fever`) 이펙트 정의 |
| `UPhysicAudioSynth` | `UObject` | `USoundWaveProcedural` 기반 16-bit PCM 실시간 아케이드 타격음·연쇄 폭발음(콤보 피치 상승)·효과음 합성기 |
| `UPhysicSaveGame` | `USaveGame` | 최고 점수(`BestScore`), 최대 콤보(`BestCombo`), 최장 연쇄(`BestBowlingChain`), 누적 격파 수(`TotalObjectsSmashed`) 영구 디스크 저장 |
| `APhysicPlayerCharacter` | `APaperCharacter`, `IAbilitySystemInterface` | 입력을 GAS 어빌리티 발동으로 라우팅, 2D 고도 물리 및 플립북 애니메이션 동기화 |
| `AFlyingObjectBase` | `AActor` | 날아오는 물건 베이스 클래스. 이동 궤적, 2단 복합 장갑(`BossArmored` + 체력 회복 보너스), 자세별 반사 탄도 및 연쇄 폭발 처리 |
| `APhysicFragmentActor` & `APhysicImpactRingActor` | `AActor` | 2D 물리 바운스 파편 액터 및 GAS GameplayCue 연동 확산 충격파 링 + 월드 플로팅 텍스트 액터 |
| `UFragmentPoolSubsystem` | `UWorldSubsystem` | 파편 액터와 충격파 링 액터를 사전 생성해 재활용하는 오브젝트 풀링 서브시스템 |
| `AObjectWaveSpawner` | `AActor` | 우측 상/중/하 스폰 포인트에서 `UDataTable` 또는 프로시저럴 패턴에 맞춰 물건들을 스폰하는 매니저 |
| `APhysicGameState` | `AGameStateBase` | 캐릭터 `UPhysicAttributeSet`, `UPhysicAbilitySystemComponent`, `UPhysicSaveGame`과 연동하여 점수, 콤보, 연쇄 기록, 웨이브 배속 관리 |

---

## 6. 타격감(Game Feel), 프로시저럴 사운드 & UI/UX 설계

1. **히트스톱 (Hit Stop / Freeze Frame)**
   * 주먹/발/필살기 어빌리티 적중 순간 `0.04초 ~ 0.09초` 동안 `CustomTimeDilation`을 낮춰 묵직한 타격 임팩트 전달.
2. **카메라 쉐이크 & 줌 펀치 (Camera Shake & Ortho Width Pulse)**
   * 주먹/발차기 & 연쇄 충돌 시 트라우마 기반 카메라 흔들림과 직교 카메라(`BaseOrthoWidth = 1460`) 줌 펀치 효과 제공.
3. **GAS GameplayCue 월드 충격파 링 & 플로팅 텍스트 (`APhysicImpactRingActor`)**
   * 타격/연쇄 폭발/장갑 파쇄/필살기 발동 시 피격 지점에 2D 충격파 링이 확산되며 `PERFECT!`, `2 CHAIN!`, `ARMOR CRACK!`, `BOSS SMASH! +1 HP` 월드 텍스트가 떠오릅니다.
4. **프로시저럴 아케이드 사운드 합성기 (`UPhysicAudioSynth`)**
   * 외부 오디오 에셋 없이 C++에서 16-bit PCM 파형(사인파 주파수 스윕, 사각파 하모닉스, 화이트 노이즈 버스트, 아르페지오 코드)을 실시간 합성하여 재생합니다.
   * 특히 볼링 연쇄 폭발(`ChainExplosion`) 시 연쇄 횟수(`1 Chain` -> `2 Chain` -> `3 Chain`...)가 올라갈수록 사운드 피치(Pitch)가 반음씩 상승하여 극적인 쾌감을 제공합니다.
5. **영구 커리어 세이브(`UPhysicSaveGame`) & 웨이브별 무대 네온 테마 진화**
   * 최고 점수, 최대 콤보, 최장 볼링 연쇄, 누적 격파 수가 `Saved/SaveGames/PhysicSmasherCareer.sav`에 자동 저장·복원됩니다.
   * 웨이브 단계 상승 및 피버 모드 돌입 시 원경 빌딩 스카이라인 색상이 다이나믹하게 변화합니다.

---

## 7. 개발 마일스톤 (Development Roadmap)

| 단계 | 목표 | 세부 구현 항목 | 상태 |
| :---: | :--- | :--- | :---: |
| **Phase 1** | **기초 프로젝트 & 캐릭터/카메라 프로토타입** | • UE5 C++ 프로젝트 생성 (`Paper2D`, `GameplayAbilities` 플러그인 활성화)<br/>• 2D 직교(Orthographic) 사이드뷰 카메라 및 바닥/배경 스크롤 구성<br/>• `APhysicPlayerCharacter` 확대 스케일 및 상·중·하 반응형 타격 조준점 구현 | **완료** |
| **Phase 2** | **GAS 어빌리티 & 약점 매칭 시스템** | • `UPhysicAbilitySystemComponent`, `UPhysicAttributeSet`, Native Gameplay Tags 구현<br/>• `UGA_PhysicPunch`, `UGA_PhysicKick`, `UGA_PhysicJump`, `UGA_PhysicCrouch`, `UGA_PhysicDodge` 및 `UGameplayEffect` 4종 구현 | **완료** |
| **Phase 3** | **핵심 물리(Physics) 기믹 구현** | • **주먹 격파**: 파편 오브젝트 풀(`UFragmentPoolSubsystem`) 및 2D 물리 파편 비산 구현<br/>• **발차기 반사**: 물리 임펄스 사출 및 뒤쪽 오브젝트 **연쇄 충돌(Chain Hit)** 구현<br/>• 직선 / 포물선 / 바운스 궤적 오브젝트 구현 | **완료** |
| **Phase 4** | **타격감(Juice) & UI/게임 루프 완성** | • 히트스톱, 카메라 쉐이크, 타격 이펙트 연동<br/>• GAS 어트리뷰트(HP/Fever) 및 활성 GameplayTag 연동 UMG HUD 구현<br/>• DataTable 및 프로시저럴 웨이브 난이도 밸런싱 | **완료** |
| **Phase 5** | **심화 액션 & 프로시저럴 사운드 확장** | • **GAS 충격파 필살기(`UGA_PhysicShockwaveUlt`)**: `[Q]`/`[L]`/휠클릭으로 화면 전체 위협 일제 반사·폭파<br/>• **자세 연계 입체 탄도**: 숙여 대각선 어퍼킥(`S+K`), 공중 급강하 바운스킥(`W+K`), 어퍼컷 파편(`S+J`)<br/>• **2단 복합 장갑 보스(`BossArmored`)**: 1타 주먹 외피 파쇄 -> 2타 발차기 코어 반사<br/>• **16-bit PCM 프로시저럴 사운드(`UPhysicAudioSynth`)**: 타격음 및 연쇄 피치 상승 폭발음 | **완료** |
| **Phase 6** | **GAS GameplayCue, 월드 충격파 VFX & 영구 세이브** | • **GAS GameplayCue 파이프라인**: `GameplayCue.Physic.*` 4종 태그 및 `APhysicImpactRingActor` 오브젝트 풀링 확산 링 & 월드 플로팅 텍스트<br/>• **보스 2단 격파 체력 회복**: 복합 장갑 코어 반사 성공 시 `+1 HP` 회복<br/>• **영구 세이브(`UPhysicSaveGame`) & 웨이브 무대 테마 진화**: 최고 점수/연쇄/누적 격파 자동 저장 및 웨이브별 네온 배경 변화 | **완료** |
| **Phase 7** | **128x128 다관절 인체 캐릭터 & AI 자동 시연 쇼케이스** | • **2-Pass 다관절 인체 렌더러(`DrawArticulatedChain`)**: `128x128` 3톤 셀쉐이딩 인체 비율 무도가 및 4프레임 러닝/타격 플립북 애니메이션<br/>• **AI 자동 시연 쇼케이스 모드(`-AutoDemo` / `[Tab]` / `[F1]`)**: 전방 오브젝트 고도·약점·거리 실시간 분석 및 GAS 어빌리티 자율 시연 | **완료** |
| **Phase 8** | **웨이브 돌파 특성(Perk) 각성 & 보스 웨이브 공세** | • **웨이브 돌파 3종 특성 순환 각성**: 달인의 안목(타격 사거리/스윗스팟 `+12%`), 기공 공명(피버 충전 `+20%`), 금강불괴(연쇄 점수 `+25%` & 체력 `+1` 회복)<br/>• **3웨이브 주기 보스 웨이브(`Boss Wave`)**: Wave 3, 6, 9마다 중장갑 보스 코어 집중 공세 패턴 및 HUD 특성 레벨/보스 배지 표시 | **완료** |
