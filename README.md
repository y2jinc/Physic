# Physic Smasher (가제)

Unreal Engine 5 (**Paper2D + C++ & Blueprint**) 기반 **2D 횡스크롤 물리 격파 액션 런 게임** 프로젝트입니다.

---

## 1. 핵심 게임플레이 특징
- **횡스크롤 러닝 & 3단 고도(상·중·하) 대응**:
  - 플레이어는 화면 좌측(`X = -460`)에서 달리고, 우측(`X = +980`)에서 **상단(`Z = 245`) · 중단(`Z = 135`) · 하단(`Z = 52`)** 3개 고도 라인을 따라 다양한 물체들이 직선/포물선/바운스 궤적으로 날아옵니다.
  - **점프 (`W` / `Space` / `Up`)**: 하단 위험물을 뛰어넘고 상단(High) 물체를 공중 타격합니다.
  - **숙이기 (`S` / `Down`)**: 상단·중단 위험물을 흘려보내고 하단(Low) 물체를 로우킥/어퍼컷으로 타격합니다.
  - **회피 (`Shift` / `A` / `Left`)**: 순간 백스텝 무적 프레임(I-Frame)으로 파괴 불가 위험물을 회피하고 `JUST DODGE!` 보너스 점수 및 피버 게이지를 획득합니다.
- **주먹(Punch) vs 발차기(Kick) 약점 매칭, 2단 복합 장갑 & 2D 물리 리액션**:
  - **주먹 (`J` / `Z` / 마우스 좌클릭)**: `[PunchOnly]`(붉은 오라 나무 상자)를 타격하여 다수의 2D 물리 파편(`APhysicFragmentActor`)으로 산산조각 냅니다. 숙이기(`S`) 상태에서 타격 시 어퍼컷 상향 파편 궤적이 발동합니다.
  - **발차기 (`K` / `X` / 마우스 우클릭)**: `[KickOnly]`(푸른 오라 철제 드럼통)를 강하게 걷어차 우측(`+X`) 뒤로 반사 사출합니다. 자세에 따라 **수평 강슛(기본)**, **대각선 어퍼킥(`S+K`, 중·상단 관통)**, **공중 급강하 바운스킥(`W+K`, 지면 바운스 후 전 레인 휩쓸기)** 탄도로 날아가며 후속 물체들과 **연쇄 폭발(Chain Hit)** 을 일으킵니다.
  - **2단 복합 장갑 보스 타겟 (`BossArmored`)**: 붉은/황금 외피와 푸른 코어를 지닌 대형 장갑 표적입니다. **1타 주먹(`J`)** 으로 외피를 박살 내 뒤로 밀쳐낸 뒤, 노출된 푸른 코어를 **2타 발차기(`K`)** 로 차서 특대형 볼링 투사체로 날려 보낼 수 있습니다.
  - **GAS 충격파 필살기 (`Q` / `L` / 마우스 휠클릭)**: 피버 게이지 50%를 소모(피버 타임 중에는 무료)하여 화면 내 모든 위협물을 일제히 반사 사출 및 폭파시킵니다.
  - **프로시저럴 16-bit PCM 사운드 합성 (`UPhysicAudioSynth`)**: 외부 오디오 파일 없이 C++에서 실시간 합성되는 타격음과 연쇄 폭발 시 피치가 계단식으로 상승하는 아케이드 사운드를 재생합니다.

---

## 2. 조작 방법 (Controls)

| 동작 | 키보드 / 마우스 입력 | 설명 |
| :--- | :--- | :--- |
| **주먹 (Punch)** | `J`, `Z`, `마우스 좌클릭` | 붉은 상자(`[PunchOnly]`) 즉시 파편 분쇄 & 복합 장갑(`[BossArmored]`) 1타 외피 파쇄 |
| **발차기 (Kick)** | `K`, `X`, `마우스 우클릭` | 푸른 드럼통(`[KickOnly]`) & 노출 코어 반사 사출 (`S+K`: 대각선 어퍼킥 / `W+K`: 급강하 바운스킥) |
| **충격파 필살기 (Ultimate)** | `Q`, `L`, `마우스 휠클릭` | 피버 게이지 50% 소모(피버 중 무료), 화면 전체 오브젝트 일제 반사·분쇄 |
| **점프 (Jump)** | `W`, `Space`, `Up` | 하단 장애물 회피 및 상단(High) 라인 타격 |
| **숙이기 (Crouch)** | `S`, `Down`, `Left Ctrl` | 상·중단 장애물 회피 및 하단(Low) 라인 타격 (공중 입력 시 급강하) |
| **회피 (Dodge)** | `Left Shift`, `A`, `Left` | 백스텝 무적(I-Frame) 회피 및 `JUST DODGE!` 보너스 |
| **AI 자동 시연 토글** | `Tab`, `F1` | 실시간 AI 오토플레이 쇼케이스 모드 ON/OFF 전환 |
| **라운드 재시작** | `R`, `Enter` (또는 UI 버튼) | 즉시 라운드 초기화 및 재시작 |

---

## 3. C++ & GAS 아키텍처 (`Source/Physic`)

- [`PhysicGameplayTags.h`](Source/Physic/Public/PhysicGameplayTags.h): 어빌리티(`Ability.Action.Punch/Kick/Ultimate`, `Ability.Movement.Jump/Crouch/Dodge`), 자세(`State.Stance.*`), 무적(`State.Dodging.Invincible`), 경직(`State.Debuff.Stunned`), 피버(`State.Buff.Fever`), 쿨다운(`Cooldown.*`), 연출(`GameplayCue.Physic.*`) Native Gameplay Tags 정의
- [`UPhysicAbilitySystemComponent`](Source/Physic/Public/PhysicAbilitySystemComponent.h) & [`UPhysicAttributeSet`](Source/Physic/Public/PhysicAttributeSet.h): GAS 어빌리티 부여·태그 발동, `TriggerPhysicGameplayCue` 실행 컴포넌트 및 `Health`/`MaxHealth`, `FeverGauge`/`MaxFeverGauge` 어트리뷰트 셋
- [`UPhysicGameplayAbility` 외 6종](Source/Physic/Public/PhysicGameplayAbilities.h): `UGA_PhysicPunch`, `UGA_PhysicKick`, `UGA_PhysicShockwaveUlt`, `UGA_PhysicJump`, `UGA_PhysicCrouch`, `UGA_PhysicDodge` 및 `UGameplayEffect` 4종(`UGE_PhysicDamage`, `UGE_PhysicFeverGain`, `UGE_PhysicStun`, `UGE_PhysicFeverState`)
- [`UPhysicAudioSynth`](Source/Physic/Public/PhysicAudioSynth.h): `USoundWaveProcedural` 기반 16-bit PCM 실시간 아케이드 사운드 합성기(타격음, 장갑 파쇄음, 연쇄 피치 상승 폭발음, 필살기 충격파 등 11종)
- [`UPhysicSaveGame`](Source/Physic/Public/PhysicSaveGame.h): 최고 점수(`BestScore`), 최대 콤보(`BestCombo`), 최장 볼링 연쇄(`BestBowlingChain`), 누적 격파 수(`TotalObjectsSmashed`) 영구 로컬 저장(`PhysicSmasherCareer.sav`) 클래스
- [`PhysicTypes.h`](Source/Physic/Public/PhysicTypes.h): 고도(`EFlightLane`), 자세(`ECharacterStance`), 공격(`EAttackType`), 약점(`EObjectWeakness`, `BossArmored` 포함), 궤적(`EFlyingTrajectory`), 판정(`EHitJudgement`) 열거형 및 DataTable 행 구조체(`FFlyingObjectWaveRow`), 물리 상수 정의
- [`UPhysicSpriteFactory`](Source/Physic/Public/PhysicSpriteFactory.h): 외부 바이너리 텍스처 의존 없이 즉시 실행·시각 구분이 가능한 Paper2D 런타임 픽셀아트 `UTexture2D` · `UPaperSprite` · `UPaperFlipbook` 프로시저럴 생성 및 캐싱 팩토리
- [`APhysicPlayerCharacter`](Source/Physic/Public/PhysicPlayerCharacter.h): `APaperCharacter` + `IAbilitySystemInterface` 기반 3단 고도 제어, 주먹·발차기·필살기 어빌리티 발동, 스윗스팟 타이밍 판정(`PERFECT`/`GREAT`/`GOOD`), 역경직(Hit Stop) 및 AI 자동 시연(`UpdateAutoDemoAI`) 구현
- [`AFlyingObjectBase`](Source/Physic/Public/FlyingObjectBase.h): 직선·포물선·바운스 2D 비행 물리, 2단 복합 장갑(`BossArmored`) 주먹→발차기 연계 기믹(성공 시 `+1 HP` 회복), 자세별 입체 반사 탄도(어퍼킥/다이버킥) 및 후속 오브젝트 도미노 연쇄 격파(`ShatterFromChainHit`) 구현
- [`APhysicFragmentActor` & `APhysicImpactRingActor`](Source/Physic/Public/PhysicFragmentActor.h) & [`UFragmentPoolSubsystem`](Source/Physic/Public/FragmentPoolSubsystem.h): XZ 2D 평면 물리 파편 액터, GAS GameplayCue 연동 2D 확산 충격파 링/월드 플로팅 텍스트 액터 및 `UWorldSubsystem` 기반 오브젝트 풀링 시스템
- [`AObjectWaveSpawner`](Source/Physic/Public/ObjectWaveSpawner.h): `UDataTable` 기반 웨이브 및 6종의 프로시저럴 리듬/도미노/복합장갑 보스 웨이브 패턴 생성기 & 오브젝트 풀 매니저
- [`APhysicStageScenery`](Source/Physic/Public/PhysicStageScenery.h): 물리 바닥 콜리전, 우→좌 무한 스크롤 바닥 타일 및 웨이브별 다이나믹 컬러 진화 패럴랙스 빌딩 배경, 3단 고도 가이드 라인, 자세 연동 3단 타격 조준점(`LaneTargetReticles`)
- [`APhysicGameMode`](Source/Physic/Public/PhysicGameMode.h), [`APhysicGameState`](Source/Physic/Public/PhysicGameState.h), [`APhysicPlayerController`](Source/Physic/Public/PhysicPlayerController.h), [`UPhysicHUDWidget`](Source/Physic/Public/PhysicHUDWidget.h): 2D 직교(Orthographic) 사이드뷰 카메라 제어, 타격 카메라 쉐이크 & 줌 펀치(Zoom Punch), GAS 활성 태그 및 영구 커리어 기록 연동 C++ UMG HUD 및 게임오버/재시작 루프

---

## 4. 빌드 및 실행 방법

1. **VS Code 프로젝트 파일 생성**:
   ```bat
   .\GenerateVSCodeProject.bat
   ```
2. **에디터 타겟 컴파일 (`PhysicEditor Win64 Development`)**:
   ```bat
   .\BuildEditor.bat
   ```
3. **2D 스탠드얼론 게임 즉시 실행 (`1600x900 Windowed`)**:
   ```bat
   .\PlayStandaloneGame.bat
   ```
4. **실시간 AI 자동 시연 쇼케이스 실행 (`-AutoDemo`)**:
   ```bat
   .\PlayDemoShowcase.bat
   ```
5. **Win64 독립 실행 패키지 배포 빌드 (`Dist/Windows/Physic.exe`)**:
   ```bat
   .\PackageWin64Release.bat
   ```

---

## 5. 관련 문서
- [게임 기획서 (GDD)](./docs/GDD.md)
- [변경 이력 (CHANGELOG)](./CHANGELOG.md)
- [프로젝트 자율 실행 및 개발 규칙 (GEMINI.md)](./GEMINI.md)
