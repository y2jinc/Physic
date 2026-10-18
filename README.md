# Physic Smasher (가제)

Unreal Engine 5 (**Paper2D + C++ & Blueprint**) 기반 **2D 횡스크롤 물리 격파 액션 런 게임** 프로젝트입니다.

---

## 1. 핵심 게임플레이 특징
- **횡스크롤 러닝 & 3단 고도(상·중·하) 대응**:
  - 플레이어는 화면 좌측(`X = -460`)에서 달리고, 우측(`X = +980`)에서 **상단(`Z = 245`) · 중단(`Z = 135`) · 하단(`Z = 52`)** 3개 고도 라인을 따라 다양한 물체들이 직선/포물선/바운스 궤적으로 날아옵니다.
  - **점프 (`W` / `Space` / `Up`)**: 하단 위험물을 뛰어넘고 상단(High) 물체를 공중 타격합니다.
  - **숙이기 (`S` / `Down`)**: 상단·중단 위험물을 흘려보내고 하단(Low) 물체를 로우킥/어퍼컷으로 타격합니다.
  - **회피 (`Shift` / `A` / `Left`)**: 순간 백스텝 무적 프레임(I-Frame)으로 파괴 불가 위험물을 회피하고 `JUST DODGE!` 보너스 점수 및 피버 게이지를 획득합니다.
- **주먹(Punch) vs 발차기(Kick) 약점 매칭 & 2D 물리 리액션**:
  - **주먹 (`J` / `Z` / 마우스 좌클릭)**: `[PunchOnly]`(붉은 오라 나무 상자)를 타격하여 다수의 2D 물리 파편(`APhysicFragmentActor`)으로 산산조각 냅니다.
  - **발차기 (`K` / `X` / 마우스 우클릭)**: `[KickOnly]`(푸른 오라 철제 드럼통)를 강하게 걷어차 우측(`+X`) 뒤로 맹렬히 반사 사출합니다. 반사된 물체는 뒤따라오던 물체들과 도미노처럼 충돌하며 **연쇄 폭발(Chain Hit)** 과 추가 파편을 일으킵니다.
  - **약점 불일치(Mismatch) 페널티**: 발차기 전용 물체를 주먹으로 치거나(손 저림 경직) 주먹 전용 물체를 발로 차면 짧은 가드 경직(`0.42s`)과 함께 콤보가 초기화됩니다.
  - **피버 모드 (Fever Time)**: 콤보와 연쇄 격파로 피버 게이지가 100% 차오르면 7초간 모든 물체가 황금빛 `[FreeHit]` 상태가 되어 주먹·발 구분 없이 무제한 파편 격파 및 볼링 연쇄 반사가 발동합니다.

---

## 2. 조작 방법 (Controls)

| 동작 | 키보드 / 마우스 입력 | 설명 |
| :--- | :--- | :--- |
| **주먹 (Punch)** | `J`, `Z`, `마우스 좌클릭` | 붉은 오라 상자(`[PunchOnly]`)를 2D 물리 파편으로 즉시 분쇄 |
| **발차기 (Kick)** | `K`, `X`, `마우스 우클릭` | 푸른 오라 드럼통(`[KickOnly]`)을 우측 뒤로 반사 사출하여 뒤쪽 물체 연쇄 폭파 |
| **점프 (Jump)** | `W`, `Space`, `Up` | 하단 장애물 회피 및 상단(High) 라인 타격 |
| **숙이기 (Crouch)** | `S`, `Down`, `Left Ctrl` | 상·중단 장애물 회피 및 하단(Low) 라인 타격 |
| **회피 (Dodge)** | `Left Shift`, `A`, `Left` | 백스텝 무적(I-Frame) 회피 및 `JUST DODGE!` 보너스 |
| **라운드 재시작** | `R`, `Enter` (또는 UI 버튼) | 즉시 라운드 초기화 및 재시작 |

---

## 3. C++ & GAS 아키텍처 (`Source/Physic`)

- [`PhysicGameplayTags.h`](Source/Physic/Public/PhysicGameplayTags.h): 어빌리티(`Ability.Action.Punch/Kick`, `Ability.Movement.Jump/Crouch/Dodge`), 자세(`State.Stance.*`), 무적(`State.Dodging.Invincible`), 경직(`State.Debuff.Stunned`), 피버(`State.Buff.Fever`) Native Gameplay Tags 정의
- [`UPhysicAbilitySystemComponent`](Source/Physic/Public/PhysicAbilitySystemComponent.h) & [`UPhysicAttributeSet`](Source/Physic/Public/PhysicAttributeSet.h): GAS 어빌리티 부여·태그 발동 컴포넌트 및 `Health`/`MaxHealth`, `FeverGauge`/`MaxFeverGauge` 어트리뷰트 셋
- [`UPhysicGameplayAbility` 외 5종](Source/Physic/Public/PhysicGameplayAbilities.h): `UGA_PhysicPunch`, `UGA_PhysicKick`, `UGA_PhysicJump`, `UGA_PhysicCrouch`, `UGA_PhysicDodge` 및 `UGameplayEffect` 4종(`UGE_PhysicDamage`, `UGE_PhysicFeverGain`, `UGE_PhysicStun`, `UGE_PhysicFeverState`)
- [`PhysicTypes.h`](Source/Physic/Public/PhysicTypes.h): 고도(`EFlightLane`), 자세(`ECharacterStance`), 공격(`EAttackType`), 약점(`EObjectWeakness`), 궤적(`EFlyingTrajectory`), 판정(`EHitJudgement`) 열거형 및 DataTable 행 구조체(`FFlyingObjectWaveRow`), 물리 상수 정의
- [`UPhysicSpriteFactory`](Source/Physic/Public/PhysicSpriteFactory.h): 외부 바이너리 텍스처 의존 없이 즉시 실행·시각 구분이 가능한 Paper2D 런타임 픽셀아트 `UTexture2D` · `UPaperSprite` · `UPaperFlipbook` 프로시저럴 생성 및 캐싱 팩토리
- [`APhysicPlayerCharacter`](Source/Physic/Public/PhysicPlayerCharacter.h): `APaperCharacter` + `IAbilitySystemInterface` 기반 3단 고도 제어(점프/숙이기/회피 어빌리티), 주먹·발차기 어빌리티 스윗스팟 타이밍 판정(`PERFECT`/`GREAT`/`GOOD`), 역경직(Hit Stop) 구현
- [`AFlyingObjectBase`](Source/Physic/Public/FlyingObjectBase.h): 직선·포물선·바운스 2D 비행 물리, 주먹 타격 시 파편화, 발차기 타격 시 우측 역방향 반사 사출 및 후속 오브젝트 도미노 연쇄 격파(`ShatterFromChainHit`) 구현
- [`APhysicFragmentActor`](Source/Physic/Public/PhysicFragmentActor.h) & [`UFragmentPoolSubsystem`](Source/Physic/Public/FragmentPoolSubsystem.h): XZ 2D 평면 물리 및 바닥 바운스/회전이 적용된 파편 액터와 `UWorldSubsystem` 기반 오브젝트 풀링 시스템
- [`AObjectWaveSpawner`](Source/Physic/Public/ObjectWaveSpawner.h): `UDataTable` 기반 웨이브 및 6종의 프로시저럴 리듬/도미노 볼링 웨이브 패턴 생성기 & 오브젝트 풀 매니저
- [`APhysicStageScenery`](Source/Physic/Public/PhysicStageScenery.h): 물리 바닥 콜리전, 우→좌 무한 스크롤 바닥 타일 및 패럴랙스 빌딩 배경, 3단 고도 가이드 라인, 자세 연동 3단 타격 조준점(`LaneTargetReticles`)
- [`APhysicGameMode`](Source/Physic/Public/PhysicGameMode.h), [`APhysicGameState`](Source/Physic/Public/PhysicGameState.h), [`APhysicPlayerController`](Source/Physic/Public/PhysicPlayerController.h), [`UPhysicHUDWidget`](Source/Physic/Public/PhysicHUDWidget.h): 2D 직교(Orthographic) 사이드뷰 카메라 제어, 타격 카메라 쉐이크 & 줌 펀치(Zoom Punch), GAS 활성 태그 연동 C++ UMG HUD 및 게임오버/재시작 루프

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

---

## 5. 관련 문서
- [게임 기획서 (GDD)](./docs/GDD.md)
- [변경 이력 (CHANGELOG)](./CHANGELOG.md)
- [프로젝트 자율 실행 및 개발 규칙 (GEMINI.md)](./GEMINI.md)
