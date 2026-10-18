# Project: Physic Smasher (가제) — 게임 기획서 (GDD)

> [!NOTE]
> 본 문서는 **Unreal Engine 5 (Paper2D + C++ & Blueprint 혼합)** 기반으로 개발하는 **2D 횡스크롤 물리 격파 런 액션 게임**의 실전 기획 및 시스템 설계서입니다.

---

## 1. 게임 개요 (Game Overview)

| 항목 | 내용 |
| :--- | :--- |
| **프로젝트명** | **Physic Smasher (가제: 피직스 스매셔)** |
| **장르** | 2D 횡스크롤 리듬/순발력 물리 격파 액션 (Side-Scrolling Physics Action Runner) |
| **플랫폼 / 조작** | PC (키보드 조작 중심 — Unreal Enhanced Input System) |
| **엔진 및 기술 스택** | Unreal Engine 5 / Paper2D (및 PaperZD) / C++ (코어 로직·물리·풀링) + Blueprint (데이터·연출·UI) |
| **핵심 컨셉** | **"상·중·하로 날아오는 물건을 순간 판단하여 주먹으로 박살 내거나, 발로 걷어차 뒤쪽 물건까지 연쇄 폭파시키는 호쾌한 2D 물리 타격 액션"** |

---

## 2. 핵심 게임플레이 & 코어 루프 (Core Gameplay Loop)

캐릭터는 화면 좌측(고정 X축 또는 소폭 이동 구역)에서 우측을 향해 달리는 연출을 취하며, 배경이 우측에서 좌측으로 스크롤됩니다. 화면 우측 밖에서 **상(High) · 중(Mid) · 하(Low)** 3개의 고도로 다양한 물건들이 날아옵니다.

```mermaid
flowchart LR
    A["오브젝트 스폰 및 접근<br/>(상/중/하 고도 + 주먹/발/위험 속성)"] --> B["플레이어 순간 판단<br/>(고도 파악 & 약점 속성 식별)"]
    B --> C["자세 및 위치 제어<br/>(점프 / 기본 / 숙이기 / 회피)"]
    C --> D{"공격 or 회피"}
    D -- "주먹(Punch) 적중" --> E["물리 파편화 (Shatter)<br/>조각들이 물리 엔진으로 사방에 튐"]
    D -- "발(Kick) 적중" --> F["물리 반사 사출 (Kick Reflection)<br/>날아간 물건이 뒤쪽 물건들을 연쇄 격파"]
    D -- "회피(Dodge) 성공" --> G["아슬아슬 회피 보너스<br/>(Just Dodge 게이지/점수)"]
    D -- "오판정 / 피격" --> H["가드 경직(Stun) 또는 체력 감소<br/>콤보 초기화"]
    E & F & G --> I["콤보 & 피버 게이지 상승<br/>스크롤 속도 및 웨이브 난이도 증가"]
```

### 2.1 화면 및 레인(고도) 구성
* **캐릭터 위치**: 화면 좌측 약 `20% ~ 25%` 지점 기준선.
* **3단 고도 라인 (Flight Lanes)**:
  * **상단 (High Lane)**: 캐릭터 머리 위 고도. **점프(Jump)** 상태에서 공격 가능하며, 가만히 서 있거나 숙이면 스쳐 지나감(또는 큰 물체는 서 있을 때 피격).
  * **중단 (Mid Lane)**: 캐릭터 가슴/몸통 고도. **기본 서 있는 상태(Standing)**에서 즉시 타격 가능하며, **숙이기(Crouch)** 또는 **점프(High Jump)**로 회피 가능.
  * **하단 (Low Lane)**: 캐릭터 발목/바닥 고도. **점프(Jump)**로 뛰어넘어 회피하거나, **숙이기(Crouch)/하단 판정**으로 타격 가능.

---

## 3. 조작 체계 및 액션 설계 (Controls & Action System)

PC 키보드 기준 직관적인 **왼손(자세/고도/회피) + 오른손(주먹/발 타격)** 2분할 조작계를 기본으로 채택합니다.

### 3.1 키보드 매핑 (기본안)

| 구분 | 입력 키 (기본 / 대체) | 액션명 | 역할 및 판정 |
| :---: | :---: | :--- | :--- |
| **자세/고도** | `W` / `Space` / `↑` | **점프 (Jump)** | **상단(High)** 물체 타격 위치로 상승 & **하단(Low)** 장애물 회피 |
| **자세/고도** | `S` / `↓` | **숙이기 (Crouch / Slide)** | **상·중단** 장애물 회피 & **하단(Low)** 물체 타격 자세 전환 |
| **회피** | `Shift` / `A` / `←` | **회피 (Dodge / Backstep)** | 짧은 무적 시간(I-Frame) 부여, 파괴 불가 위험물 긴급 회피 |
| **공격 1** | `J` / `Z` / `마우스 좌클릭` | **주먹 (Punch)** | **[주먹 약점]** 물체 즉시 파편화 파괴 (빠른 선후딜, 연타 특화) |
| **공격 2** | `K` / `X` / `마우스 우클릭` | **발차기 (Kick)** | **[발 약점]** 물체를 우측 뒤로 강하게 날려 **연쇄 충돌(Chain Hit)** 유발 |

> [!TIP]
> **고도 타격 조작 옵션 (프로토타입 테스트 시 선택 가능)**
> 1. **자세 조합형 (현재 기본안)**: `점프(W)` 중 `J/K` → 상단 타격 / `기본` 상태에서 `J/K` → 중단 타격 / `숙이기(S)` 중 `J/K` → 하단 타격. (직접 점프하고 피하는 플랫포머 액션성이 강함)
> 2. **자동 고도 추격형 (리듬게임 스타일 변형)**: 기본 공격은 중단, 점프/숙이기는 회피 위주로 쓰되 공격 범위 판정을 넉넉히 주는 방식. (초보자 진입장벽 완화)

### 3.2 주먹(Punch) vs 발(Kick) 약점 매칭 시스템

날아오는 모든 파괴 가능 오브젝트는 직관적인 **시각적 코드(색상 테두리/재질)**로 약점이 구분됩니다.

| 구분 | 주먹 약점 (Punch Target) | 발차기 약점 (Kick Target) | 파괴 불가 / 위험물 (Hazard) |
| :--- | :--- | :--- | :--- |
| **시각적 힌트** | **붉은색/주황색 외곽선** & 깨지기 쉬운 재질 | **푸른색/청록색 외곽선** & 묵직하고 단단한 재질 | **보라색/검은색 경고 이펙트** & 가시/폭탄 외형 |
| **대표 오브젝트** | 나무 상자, 얼음 덩어리, 유리병, 벽돌, 도자기 | 철제 드럼통, 타이어, 볼링공, 강철 방패, 폭탄통 | 가시 철구, 고압 전류 구체, 레이저 빔 |
| **정답 타격 시** | **산산조각 파편화(Shatter)**<br/>수많은 물리 조각으로 갈라지며 사방으로 튐 | **물리 반사 사출(Kick Launch)**<br/>강한 임펄스를 받아 우측으로 날아가 뒤의 물체들을 연쇄 폭파 | 타격 불가 — **점프 / 숙이기 / 회피(Dodge)**로 통과해야 함 |
| **오판정 시 (Mismatch)** | 발로 찰 경우: 깔끔히 깨지지 않거나 콤보 보너스 상실 (또는 경직) | 주먹으로 칠 경우: **손이 튕겨 나가며 짧은 경직(Hand Stun)** 발생! | 주먹/발로 건드릴 경우: 즉시 폭발하거나 피격 데미지 |

---

## 4. 물리(Physics) 기믹 상세 설계 (`Physic` 코어)

프로젝트의 핵심 정체성인 **2D 물리 연출**을 극대화하기 위해 다음 3가지 물리 시스템을 구현합니다.

```mermaid
sequenceDiagram
    participant Player as 플레이어 (Character)
    participant ObjA as 앞선 물체 (Kick 약점)
    participant ObjB as 뒤따르는 물체들 (상/중/하)
    participant Pool as 파편 풀 (Fragment Pool)

    ObjA->>Player: 우측에서 중단(Mid)으로 날아옴
    Player->>ObjA: 발차기(Kick) 적중!
    Note over Player,ObjA: Hit Stop (0.05초) + 카메라 쉐이크
    ObjA->>ObjA: Collision 채널을 'ReflectedObject'로 변경<br/>우측 상단(+X, +Z) 강한 Impulse & 회전력 부여
    ObjA->>ObjB: 고속으로 날아가 뒤따르던 물체들과 물리 충돌!
    ObjB->>Pool: 연쇄 파괴(Chain Shatter) 트리거!
    Pool-->>ObjB: 다수의 2D 물리 파편 스폰 & 사방으로 비산
    ObjB-->>Player: 연쇄 격파 보너스 점수 + 피버 게이지 대량 획득
```

### 4.1 2D 물리 평면 구속 (2D Planar Constraint)
* 언리얼 엔진의 Chaos Physics를 사용하되, 모든 물리 액터(`AFlyingObjectBase`, 파편 액터)의 BodyInstance에 **`Lock Axis: Y축 이동 고정, X/Z축 회전 고정 (Y축 회전만 허용)`**을 강제합니다.
* 이를 통해 2D 스프라이트들이 3D 깊이(Y축)로 이탈하지 않고 완벽한 2D 평면(X-Z 평면) 위에서 충돌, 반사, 회전을 수행합니다.

### 4.2 주먹 타격: 2D 스프라이트 파편화 (Sprite Shatter & Gibs)
* 주먹으로 `[Punch 약점]` 물체를 타격하면 원본 액터는 비활성화(또는 풀 반환)되고, 즉시 해당 위치에 **4~8개의 조각 스프라이트(Fragments)**가 스폰됩니다.
* 각 파편은 타격 방향 벡터(`HitDirection`) + 랜덤 퍼짐 각도(`Random Cone`)로 `AddImpulse`와 `AddAngularImpulseInDegrees`를 받아 화면 우측 및 상하로 시원하게 튀어 나갑니다.
* 파편들은 바닥과 한두 번 통통 튀며(Restitution/Bounciness 설정) 배경 스크롤 속도에 맞춰 좌측 뒤로 흘러가다 사라집니다.

### 4.3 발차기 타격: 물리 반사 사출 & 연쇄 충돌 (Kick Reflection & Chain Hit)
* 발차기로 `[Kick 약점]` 물체를 타격하면 물체가 즉시 사라지지 않고 **물리 시뮬레이션(`SimulatePhysics = true`)이 활성화**되며 날아온 반대 방향(우측)으로 강력한 임펄스를 받습니다.
* **궤적 변화**:
  * **직선 강슛**: 중단/하단 발차기 시 수평에 가까운 고속 탄도로 날아가 같은 레인 뒤쪽 물체들을 관통/연쇄 격파.
  * **대각선 띄워 차기**: 상단/중단 조합에 따라 대각선 위로 솟구치며 상단 레인의 물체나 포물선으로 날아오는 물체를 요격.
* **연쇄 판정 (Chain Reaction)**:
  * 발에 차여 날아가는 물체(`Reflected` 상태)는 속성(주먹/발/위험물)을 불문하고 **부딪히는 모든 뒤쪽 물체를 무조건 파편화 폭파**시킵니다!
  * 연쇄 격파 시 `1 Chain!`, `2 Chain!`, `3 Chain!` 팝업과 함께 기하급수적인 점수 및 피버 게이지를 획득합니다.

### 4.4 날아오는 궤적의 물리 다양성
* **직선형 (Linear)**: 일정한 속도로 상/중/하 레인을 따라 직진.
* **포물선형 (Parabolic / Lob)**: 중력의 영향을 받아 포물선을 그리며 상단→중단→하단으로 떨어지는 투척물 (타격 타이밍에 따라 요구 고도가 달라짐).
* **바운스형 (Bouncing)**: 바닥을 통통 튀면서 하단↔중단 고도를 오가는 탱탱볼/타이어류 오브젝트.

---

## 5. 언리얼 엔진 시스템 아키텍처 (C++ & Blueprint)

Paper2D 기반의 성능과 확장성을 위해 **C++에서 핵심 판정·물리·오브젝트 풀링**을 처리하고, **Blueprint 및 DataTable에서 에셋 할당·웨이브 디자인·이펙트/UI 연출**을 담당합니다.

```mermaid
classDiagram
    class APhysicGameMode {
        +float CurrentScrollSpeed
        +StartStage()
        +OnGameOver()
    }

    class APhysicPlayerCharacter {
        +ECharacterStance CurrentStance
        +Jump()
        +StartCrouch()
        +PerformDodge()
        +PerformPunch()
        +PerformKick()
        +ExecuteHitTrace(EAttackType AttackType)
    }

    class AFlyingObjectBase {
        +EFlightLane FlightLane
        +EObjectWeakness WeaknessType
        +EFlyingTrajectory TrajectoryType
        +bool bIsReflected
        +OnHitByPlayer(EAttackType AttackType)
        +ShatterIntoFragments(FVector ImpulseDir)
        +LaunchAsReflected(FVector KickImpulse)
    }

    class UFragmentPoolSubsystem {
        +SpawnFragments(UPaperSprite* Source, FTransform Transform, FVector Impulse)
        +ReturnFragmentToPool(APhysicFragmentActor* Fragment)
    }

    class AObjectWaveSpawner {
        +UDataTable* WaveDataTable
        +SpawnNextObject()
    }

    APhysicGameMode --> AObjectWaveSpawner : Controls
    APhysicPlayerCharacter ..> AFlyingObjectBase : Hits (Punch/Kick)
    AFlyingObjectBase ..> UFragmentPoolSubsystem : Requests Gibs
    AObjectWaveSpawner --> AFlyingObjectBase : Spawns/Pools
```

### 5.1 핵심 C++ 클래스 목록 (`Source/Physic/`)

| 클래스명 | 부모 클래스 | 주요 역할 |
| :--- | :--- | :--- |
| `APhysicPlayerCharacter` | `APaperCharacter` (또는 `APaperZDCharacter`) | 키보드 입력(Enhanced Input) 처리, 점프/숙이기/회피 상태 관리, 주먹/발 히트박스 판정, 가드 경직/피격 처리 |
| `AFlyingObjectBase` | `AActor` | 날아오는 물건 베이스 클래스. `UPaperSpriteComponent` + 콜리전 보유. 이동 궤적(직선/포물선/바운스) 업데이트 및 피격 시 파편화/반사 물리 전환 |
| `APhysicFragmentActor` | `AActor` | 물건이 깨질 때 생성되는 개별 파편 액터. 가벼운 2D 물리 충돌 및 수명(LifeSpan) 후 풀 복귀 |
| `UFragmentPoolSubsystem` | `UWorldSubsystem` | 파편 액터 및 날아오는 오브젝트를 사전 생성해 재활용하는 오브젝트 풀링 서브시스템 (프레임 드랍 방지) |
| `AObjectWaveSpawner` | `AActor` | 우측 상/중/하 스폰 포인트에서 `UDataTable` 패턴에 맞춰 물건들을 스폰하는 매니저 |
| `UPhysicGameInstance` / `APhysicGameState` | `UGameInstance` / `AGameStateBase` | 현재 점수, 최대 콤보, 연쇄 격파(Chain) 카운트, 피버 게이지 및 스테이지 속도 배율 관리 |

### 5.2 핵심 열거형 및 데이터 구조체 (`PhysicTypes.h`)

```cpp
UENUM(BlueprintType)
enum class EFlightLane : uint8
{
    High    UMETA(DisplayName = "상단 (High)"),
    Mid     UMETA(DisplayName = "중단 (Mid)"),
    Low     UMETA(DisplayName = "하단 (Low)")
};

UENUM(BlueprintType)
enum class EAttackType : uint8
{
    Punch   UMETA(DisplayName = "주먹 (Punch)"),
    Kick    UMETA(DisplayName = "발차기 (Kick)")
};

UENUM(BlueprintType)
enum class EObjectWeakness : uint8
{
    PunchOnly           UMETA(DisplayName = "주먹 전용 (파편 파괴)"),
    KickOnly            UMETA(DisplayName = "발차기 전용 (물리 반사)"),
    FreeHit             UMETA(DisplayName = "만능 (주먹/발 모두 가능)"),
    HazardUnbreakable   UMETA(DisplayName = "위험물 (회피 필수)")
};

UENUM(BlueprintType)
enum class EFlyingTrajectory : uint8
{
    Linear      UMETA(DisplayName = "직선 비행"),
    Parabolic   UMETA(DisplayName = "포물선 낙하"),
    Bouncing    UMETA(DisplayName = "바닥 바운스")
};
```

---

## 6. 타격감(Game Feel) & UI/UX 설계

캐주얼 액션 게임에서 가장 중요한 **손맛(Juice)**을 위해 아래 연출 요소를 기본 탑재합니다.

1. **히트스톱 (Hit Stop / Freeze Frame)**
   * 주먹/발 적중 순간 `0.04초 ~ 0.07초` 동안 캐릭터와 타격 대상의 `CustomTimeDilation`을 `0.05`로 낮춰 묵직한 타격 임팩트 전달.
   * 발차기로 날린 물건이 뒤쪽 물건들을 연쇄 폭발시킬 때는 짧은 다단 히트스톱 연출.
2. **카메라 쉐이크 & 줌 펀치 (Camera Shake & Ortho Width Pulse)**
   * 주먹 타격: 짧고 날카로운 고주파 흔들림.
   * 발차기 & 연쇄 충돌: 묵직한 흔들림과 함께 직교 카메라(Orthographic) 시야각을 순간적으로 `2~3%` 줌인했다 복구하는 줌 펀치 효과.
3. **판정 등급 & 피버(Fever) 모드**
   * 타격 타이밍 거리별로 `PERFECT!` / `GREAT!` / `GOOD!` 판정 표시.
   * 연속 격파 및 연쇄 충돌로 **피버 게이지(Fever Gauge)**가 100% 차오르면 일정 시간 동안 모든 물체가 황금빛 `[FreeHit]` 상태로 변하며, 주먹/발 무엇으로 쳐도 초대형 물리 폭발과 파편이 튀는 **무쌍 피버 타임** 발동!

---

## 7. MVP 개발 마일스톤 (Development Roadmap)

| 단계 | 목표 | 세부 구현 항목 |
| :---: | :--- | :--- |
| **Phase 1** | **기초 프로젝트 & 캐릭터 프로토타입** | • UE5 C++ 프로젝트 생성 (`Paper2D` 플러그인 활성화)<br/>• 2D 직교(Orthographic) 사이드뷰 카메라 및 바닥/배경 스크롤 구성<br/>• `APhysicPlayerCharacter` 점프(상단), 기본(중단), 숙이기(하단), 회피(무적) 구현 |
| **Phase 2** | **오브젝트 스폰 & 주먹/발 타격 판정** | • 상/중/하 3레인 스포너(`AObjectWaveSpawner`) 및 `AFlyingObjectBase` 구현<br/>• 주먹(`Punch`) / 발(`Kick`) 히트박스 판정 및 약점 매칭(성공/오판정 경직) 로직 구현 |
| **Phase 3** | **핵심 물리(Physics) 기믹 구현** | • **주먹 격파**: 파편 오브젝트 풀(`UFragmentPoolSubsystem`) 및 2D 물리 파편 비산 구현<br/>• **발차기 반사**: 물리 임펄스 사출 및 뒤쪽 오브젝트 **연쇄 충돌(Chain Hit)** 구현<br/>• 포물선 / 바운스 궤적 오브젝트 추가 |
| **Phase 4** | **타격감(Juice) & UI/게임 루프 완성** | • 히트스톱, 카메라 쉐이크, 타격 이펙트/사운드 연동<br/>• 체력(HP), 콤보, 연쇄 보너스 점수, 피버 게이지 UMG UI 구현<br/>• DataTable 기반 스테이지/웨이브 난이도 밸런싱 |
