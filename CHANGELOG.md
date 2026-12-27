# Changelog

프로젝트의 주요 변경 사항을 기록합니다.

## [2026-12-27]

### Fixed & Optimized
- **웹/PC 플레이 중 프레임 멈칫거림(Hitch) 근본 원인 3종 제거 (`PhysicGameState`, `PhysicPlayerCharacter`, `PhysicAudioSynth`)**:
  1. **타격마다 실행되던 동기 `SaveGameToSlot` (Wasm OPFS 디스크 쓰기) 제거**: 최고 점수/콤보/연쇄 갱신 시 플레이 중 즉시 저장하지 않고 `bCareerSaveDirty` 플래그만 세운 뒤 웨이브 전환·게임오버·종료 시점에만 일괄 저장
  2. **일반 타격 전역 시간 정지(`SetGlobalTimeDilation(0.08f)`) 완화**: 매 타격마다 횡스크롤이 40~65ms씩 뚝뚝 멈추던 글로벌 히트스톱을 강타/필살기/피격(`>= 0.058s`) 전용 `0.022초(0.25x)` 미세 감속으로 정돈해 60fps 흐름 유지
  3. **효과음 `USoundWaveProcedural` 16슬롯 링 풀링(`GSFXWavePool`)**: 매 타격/기합마다 `NewObject`로 일회용 UObject를 생성해 Wasm GC 스파이크를 유발하던 구조를 사전 할당 풀 재사용으로 교체

## [2026-12-26]

### Packaged
- **GitHub Pages Wasm 웹 버전 자동 배포 워크플로 세팅 (`.github/workflows/deploy-wasm-pages.yml`, `.gitignore`, `Dist/Wasm/`)**:
  - GitHub 100 MB 단일 파일 푸시 제한을 회피하기 위해 `.gitignore`에서 131 MB 비압축 `Physic-Wasm-Shipping.wasm`만 제외하고 `24 MB` Brotli 압축본(`Physic-Wasm-Shipping.wasm.br`) 및 웹 에셋(`Dist/Wasm/`)을 추적하도록 구성
  - `main` 브랜치 푸시 또는 수동 실행 시 GitHub Actions가 자동으로 `brotli -d`로 `.wasm`을 복원하고 `.nojekyll`을 생성해 `actions/deploy-pages`로 GitHub Pages에 자동 배포
- **Wasm 웹 버전 고해상도(HiDPI) 렌더링 설정 적용 (`Config/DefaultEngine.ini`, `Dist/Wasm/index.html`)**:
  - `[/Script/WasmTargetPlatform.WasmTargetSettings]`에 `MaxDevicePixelRatio=2.0` (`ue-max-dpr=2`) 및 `PageArgs`에 `-WebScreenPercentage=100`을 추가해 QHD/4K 및 Windows 배율 모니터에서도 2D 캐릭터·HUD가 PC 네이티브와 동일하게 또렷한 해상도로 렌더링되도록 개선
- **최신 버전 UE 5.9 Wasm (WebAssembly + WebGPU) Shipping 웹 빌드 패키징 완료 (`Dist/Wasm/`)**:
  - 최신 모든 기능(타이틀 시작 화면, 보스 타격 단계 배지, 근거리 급변 방지, 심리스 BGM, 콤팩트 히트 스파크, 무도가 기합 사운드, Unlit 판정 텍스트, 전방 압력파 주먹 이펙트, 필살기 준비 연출, 4종 밸런스 패치)을 반영한 `Physic-Wasm-Shipping.wasm` 빌드·쿠킹·패키징 완료
  - Brotli(q11) 사전 압축 기준 전체 웹 전송 용량 **`25.6 MB`** (`138.7 MB` 원본 대비 81.5% 절감), 릴리스 보안 스캔 `0 findings` 통과 (`PlayWasmGame.bat`으로 로컬 Chrome/Edge WebGPU 실행 가능)

### Balanced & Improved
- **웹/PC 프레임 튐(Hitch) 제거 최적화 및 WebAudio BGM 볼륨 보강 (`PhysicSpriteFactory`, `PhysicAudioSynth`, `PhysicGameMode`, `FlyingObjectBase`, `DefaultEngine.ini`)**:
  - `BeginPlay()` 시점에 전 캐릭터 플립북·오브젝트·이펙트(`PrewarmAllAssets`)와 BGM/기합/효과음 전체 PCM 버퍼(`PrewarmAudioCaches`)를 사전 예열·캐싱해 플레이 중 첫 타격/자세 전환 시 발생하던 스터터링 제거
  - `AFlyingObjectBase::RefreshVisualAppearance()`에 상태 Dirty-Check를 적용해 매 프레임 불필요한 스프라이트 재설정 제거
  - Wasm `MaxDevicePixelRatio`를 `1.5`로 최적화해 또렷한 HiDPI 화질과 안정적 60fps WebGPU 프레임 유지, WebAudio `-3dB` 헤드룸을 고려해 BGM 기본 음량 보강(`0.25 → 0.32`)
- **실전 플레이테스트(Wave 1~7) 기반 난이도·게임성 4종 종합 밸런스 패치 (`PhysicGameState`, `PhysicPlayerCharacter`, `FlyingObjectBase`, `ObjectWaveSpawner`, `PhysicAutomationTests`)**:
  1. **피버·파동권 후반 밸런스 조정**: 볼링 연쇄 피버 충전량 점감(`5.2% → 1.8%`), 피버 종료 후 `4.5초` 완만 충전 구간(`35%`), 기공 공명 특성 상한 조정(`+8%/단계, 최대 1.24x`), 피버 중 무료 파동권 쿨다운 `4.5초` 적용으로 후반부 무한 피버 난이도 역전 현상 해소
  2. **아케이드 랭크 등급 컷 재설계**: `C(<15K) / B(15K+) / A(40K+) / S(85K+) / S+(160K+) / SS(280K+)` 6단계로 상향 개편해 중·후반 기록 갱신 목표감 강화
  3. **포물선/바운스 변칙 궤적 타격 판정 완화**: `Parabolic / Bouncing` 궤적 오브젝트의 수직 타격 허용 범위를 `105 → 148cm`로 확대해 불합리한 헛스윙 방지
  4. **저스트 회피 리워드 강화 (`COUNTER CRIT 2x`)**: 저스트 회피 성공 시 보너스 점수 상향(`250 → 400`) 및 **4.5초간 다음 1타 점수 2배 반격 크리티컬 버프** 부여, Wave 4+ 패턴에 중단 기뢰 추가로 회피-반격 공방 강화

### Added
- **필살기(파동권 `[Q/L]`) 사용 가능 상태 시각·청각 연출 추가 (`PhysicPlayerCharacter`, `PhysicHUDWidget`, `PhysicAutomationTests`)**:
  - 피버 게이지가 50% 이상 충전되어 필살기 발동이 가능해지는 순간 **청량한 에너지 차임 사운드 + 캐릭터 상단 `ULT READY! [Q/L]` 팝업** 발생
  - 필살기 준비 완료 상태에서 캐릭터 주변에 **푸른 기공 오라(`StanceAuraSprite`) 맥동** 연출 및 하단 HUD 피버 바 상단에 **네온 시안-골드 맥동 배지(`⚡ 파동권 필살기 준비 완료! [Q / L] 발사! ⚡`)**와 시안 글로우 바 강조 표시
  - 자동화 테스트(`Physic.UI.PauseMenuFlow`)에 50% 이상 충전 시 `IsUltimateReady()` 및 `IsUltimateReadyBadgeVisible()` 검증 추가

## [2026-12-25]

### Added
- **주먹·발차기 공격 시 무도가 기합 사운드(포먼트 음성 합성) 적용 (`Source/Physic/Public/PhysicAudioSynth.h`, `Source/Physic/Private/PhysicAudioSynth.cpp`, `Source/Physic/Private/PhysicPlayerCharacter.cpp`)**:
  - 기존 기계음 같은 사각파 스윙 비프(`EPhysicSoundType::Swing`)를 제거하고, 로젠버그 성대 펄스(Rosenberg Glottal Pulse) + 3밴드 성도 공명 포먼트 필터(`F1/F2/F3`) + 기식음 호흡 + 풍절음을 조합한 **무도가 기합 음성(`PunchKiai` 3종 "하ッ!/흡!/핫!", `KickKiai` 3종 "이야압!/하앗!/호압!")**으로 교체 및 PCM 캐싱 적용
- **실행 시 타이틀 시작 대기 화면 및 `[▶ GAME START — 게임 시작]` 버튼 추가 (`PhysicGameState`, `PhysicGameMode`, `ObjectWaveSpawner`, `PhysicPlayerController`, `PhysicPlayerCharacter`, `PhysicHUDWidget`, `PhysicAutomationTests`)**:
  - 게임 실행 직후 바로 오브젝트가 날아오지 않고, 라이브 무대 위에 아케이드 타이틀 오버레이(`StartOverlay` / `StartMenuPanel`)가 표시되어 **`▶ GAME START — 게임 시작`** 버튼을 눌러야 라운드가 시작되도록 변경 (최고 기록 요약, 챌린지 모드 토글, 종료 버튼 포함; `-AutoDemo` 실행 시에는 기존처럼 즉시 자동 시작 유지)
  - 시작 대기 중에는 웨이브 스폰·플레이 타임·캐릭터 입력·일시정지 메뉴를 안전하게 차단하고 마우스 커서를 표시하며 BGM 볼륨을 부드럽게 덕킹
  - 자동화 테스트(`Physic.UI.PauseMenuFlow`)에 시작 대기 화면 노출 및 `[게임 시작]` 전환 검증 추가

### Fixed & Improved
- **주먹·발차기 공격 궤적 이펙트 전면 개편 (`Source/Physic/Private/PhysicSpriteFactory.cpp`, `Source/Physic/Private/PhysicPlayerCharacter.cpp`)**:
  - 주먹 타격 시 정지된 톱니 꽃모양 스티커처럼 어색하던 기존 `128×128` Nearest 버스트를 제거하고, `256×160` 안티에일리어싱(`Smooth` 필터) 기반의 **정권 전방 압력파(Mach Shock-Cone) + 5가닥 고속 스피드 스트릭**으로 전면 교체 (발차기 초승달 아크도 `256×160` 안티에일리어싱으로 함께 업그레이드)
  - 공격 진행도에 따라 이펙트가 주먹 끝에서 전방으로 뻗어나가며(`88 → 126 UU`, `0.72 → 1.12x`) 부드럽게 페이드아웃되도록 동적 연출 적용
- **월드 플로팅 판정 텍스트(`PERFECT!`, `CHAIN!` 등) 검정색 출력 버그 수정 (`Source/Physic/Public/PhysicFragmentActor.h`, `Source/Physic/Private/PhysicFragmentActor.cpp`)**:
  - 라이트가 없는 2D 무대에서 `UTextRenderComponent` 기본 머티리얼(`DefaultTextMaterialOpaque`, `MSM_DefaultLit`)이 검정색으로 렌더링되던 문제를 `/Engine/EngineMaterials/UnlitText` (`MSM_Unlit`, Emissive) 머티리얼로 교체해 선명한 발광 컬러(골드/시안/화이트)로 표시되도록 수정
  - 가독성 강화를 위해 뒤에 그림자 텍스트(`FloatingPopupShadowText`) 및 타격 순간 팝 스케일 애니메이션 추가
- **확산 원형 타격 이펙트 픽셀 깨짐 제거 및 콤팩트 히트 스파크 비주얼 개선 (`Source/Physic/Public/PhysicSpriteFactory.h`, `Source/Physic/Private/PhysicSpriteFactory.cpp`, `Source/Physic/Public/PhysicFragmentActor.h`, `Source/Physic/Private/PhysicFragmentActor.cpp`)**:
  - 기존 `128×128` 최근접(Nearest) 필터 오라 링을 4배 이상 확대해 픽셀이 깨져 보이던 문제를 해결하기 위해, `256×256` 안티에일리어싱 + Smooth 필터 기반의 전용 충격파·8방향 히트 스파크 스프라이트(`GetImpactShockwaveSprite`) 신설 및 `GetAuraRingSprite`도 `192×192` Smooth 안티에일리어싱 링으로 업그레이드
  - 타격 충격파 최대 확산 크기를 콤팩트한 격투 게임 비율(`0.85~1.75배`, 기존 대비 약 1/3 면적)로 정돈하고, 타격 직후 순백 플래시 → 속성 컬러 전환 및 미세 회전 페이드아웃 연출 적용
- **플레이어 근거리 물체 속성 급변 방지 (`Source/Physic/Public/FlyingObjectBase.h`, `Source/Physic/Private/FlyingObjectBase.cpp`)**:
  - 피버 타임 시작/종료 시 화면의 모든 물체가 일괄 변신해 플레이어 코앞에서 위험물·약점이 갑자기 바뀌던 문제 해결
  - 오브젝트별 피버 전환 상태(`bFeverConverted`)를 래치(Latch)하여 **피버 진입은 플레이어로부터 `760 UU` 이상**, **피버 종료 복귀는 `920 UU` 이상** 떨어진 예측 안전 거리에서만 전환되도록 제한 (근접한 황금 수정은 끝까지 만능 타격 유지)
- **프로시저럴 BGM 반복 루프 어색함 및 화성 불협 전면 개선 (`Source/Physic/Private/PhysicAudioSynth.cpp`, `Source/Physic/Private/PhysicAutomationTests.cpp`)**:
  - **화성 불협 제거**: 모든 `A7` 마디에서 `C#(49/73)`과 반음 충돌하던 워킹 베이스 `C(36)`을 `C#(37)`로 정정
  - **심리스 무한 루프 합성**: 정확한 정수 스텝 샘플(`2506 samples/step`, `1,283,072 samples`) + 전 악기 원형 랩어라운드(Circular Wrap-Around) 테일 믹싱 + 점8분음표 원형 에코 + 연속 로우패스 필터 프리롤(256샘플)을 적용하고 경계 페이드 딥(`EdgeFadeSamples`) 제거
  - **자연스러운 4섹션 순환 구조 (`A -> B -> C -> D 브릿지 -> A`)**: 기존 A'의 고음역(`86~89`) 반복 대신 브릿지 섹션 D와 Bar 31 상승 픽업으로 교체해 무한 반복 시 이음새 없이 자연스럽게 이어지도록 개편
  - `PhysicEditor` 빌드, 자동화 테스트 4종 전원 통과 및 `Win64 Shipping` 재패키징 완료

## [2026-12-23]

### Added & Improved
- **복합 장갑 보스 2회 펀치 vs 1회 펀치 시각 구분 강화 (`Source/Physic/Public/PhysicSpriteFactory.h`, `Source/Physic/Private/PhysicSpriteFactory.cpp`, `Source/Physic/Public/FlyingObjectBase.h`, `Source/Physic/Private/FlyingObjectBase.cpp`)**:
  - 보스 상단에 회전하지 않고 수평 고정되는 **타격 단계 배지(`BossBadgeSprite`, `GetBossArmorBadgeSprite`)** 추가:
    - **2회 펀치 중장갑(Wave 6+)**: 황금 테두리 + `[빨강][빨강] → [파랑]` 2핍 배지 + 대형 스케일(`1.36x`) + 짙은 크림슨 오라(`44 UU`) 및 본체 틴트
    - **1회 펀치 보스(Wave 3~5 / 1차 파쇄 후)**: 주황 테두리 + `[빨강] → [파랑]` 1핍 배지 + 표준 보스 스케일(`1.22x`) + 주황 오라(`38 UU`)
    - **코어 노출 완료**: 시안 테두리 + `[파랑 →]` 발차기 강조 배지 + 시안 오라
  - `PhysicEditor` 빌드, 자동화 테스트 4종 전원 통과 및 `Win64 Shipping` 재패키징 완료

## [2026-12-20]

### Changed
- **오리지널 길거리 싸움꾼 보조 포즈 6종(`Crouch`, `KickLow`, `Jump`, `Dodge`, `Stun`, `Walk3`)을 전용 신규 원화로 전면 교체 (`Content/Sprites/Character/Fighter_*.png`)**:
  - 세로 스케일만 축소되어 어색해 보이던 기존 `Fighter_Crouch.png` 및 보조 포즈들을 무릎을 깊게 굽힌 자연스러운 전용 스쿼트 앉기 가드(`Fighter_Crouch.png`), 하단 스윕 킥(`Fighter_KickLow.png`), 공중 점프(`Fighter_Jump.png`), 백스텝 회피(`Fighter_Dodge.png`), 가드 브레이크 경직(`Fighter_Stun.png`), 워킹 교차 스텝(`Fighter_Walk3.png`) 원화로 교체
  - `Win64 Shipping` 재패키징 완료

- **저작권 분리를 위한 100% 오리지널 '길거리 싸움꾼(Street Brawler)' 캐릭터 전면 리디자인 (`Content/Sprites/Character/Fighter_*.png`, `Source/Physic/Private/PhysicSpriteFactory.cpp`)**:
  - 기존 류 스타일 스프라이트(`Ryu_*.png`)를 전량 제거하고, 민소매 데님 베스트·차콜 탱크톱·복싱 핸드랩/가죽 너클 글러브·올리브 카고 팬츠·레드&화이트 하이탑 스니커즈 콘셉트의 **100% 오리지널 길거리 파이터**(`Fighter_Walk1~4.png`, `Fighter_PunchMid/Low.png`, `Fighter_KickMid/Low.png`, `Fighter_Crouch/Jump/Dodge/Stun.png` 총 12종)로 전면 교체
  - `PhysicEditor` 빌드, 자동화 테스트 4종 전원 통과 및 `Win64 Shipping` 재패키징 완료

- **메인 캐릭터 이동 풋워크를 스트리트 파이터 류 레퍼런스 기반 4프레임 전진 워킹 모션으로 교체 (`Content/Sprites/Character/Ryu_Walk1~4.png`, `Source/Physic/Private/PhysicSpriteFactory.cpp`)**:
  - 기존 과도하게 앞으로 기울어지던 러닝 포즈(`Ryu_RunA/B/Pass.png`)를 제거하고, 상체를 곧게 세운 콤팩트 가드 + 발만 절도 있게 교차하며 전진하는 4프레임 워킹 일러스트(`Ryu_Walk1.png` → `Ryu_Walk2.png` → `Ryu_Walk3.png` → `Ryu_Walk4.png`)로 교체
  - 상체 흔들림을 최소화(`StepY = {0, -1, 0, -1}`)해 정통 격투 게임 특유의 안정적인 풋워크 리듬 구현

## [2026-12-19]

### Changed
- **메인 캐릭터(류 일러스트) 이동 시 4프레임 가라테 풋워크 애니메이션 추가 (`Content/Sprites/Character/Ryu_RunA.png`, `Ryu_RunB.png`, `Ryu_RunPass.png`, `Source/Physic/Private/PhysicSpriteFactory.cpp`)**:
  - 기존 단일 정지 스탠스 일러스트에 3종의 전진 스텝 일러스트(`Ryu_RunPass`, `Ryu_RunB`, `Ryu_RunA`)를 추가 제작(`256×256` 투명 배경 PNG)해 `착지(Stand) → 발 들기(RunPass) → 전진 드라이브(RunB) → 스트라이드 푸시오프(RunA)` 4프레임 풋워크 사이클 및 상하 리듬 바운스 구현

- **날아오는 오브젝트 5종을 캡콤 2D 셀쉐이딩 일러스트로 업그레이드 및 비율 축소 최적화 (`Content/Sprites/Objects/Obj_*.png`, `Source/Physic/Private/PhysicSpriteFactory.cpp`, `Source/Physic/Private/FlyingObjectBase.cpp`, `Source/Physic/Public/FlyingObjectBase.h`, `Config/DefaultGame.ini`)**:
  - 붉은 목재 상자(`Obj_PunchCrate.png`), 푸른 강철 드럼(`Obj_KickDrum.png`), 황금 크리스탈(`Obj_FreeCrystal.png`), 보라 가시 기뢰(`Obj_HazardMine.png`), 중장갑 보스 코어(`Obj_BossCore.png`) 5종을 `128×128` 투명 배경 RGBA PNG(총 `88 KB`)로 제작해 류 캐릭터와 동일한 셀쉐이딩 일러스트 화풍으로 통일
  - 과하게 크던 오브젝트 월드 크기를 **`96×96 UU → 68×68 UU`**(보스 `136 UU → 84 UU`, 오라 링 `54 → 38 UU`, 충돌 반경 `42 → 32 UU`)로 날렵하게 다듬어 3단 레인 간 가독성과 예측 플레이 시야 개선
  - `Config/DefaultGame.ini`에 `+DirectoriesToAlwaysStageAsUFS=(Path="Sprites/Objects")` 추가 및 `Win64 Shipping` 재패키징 완료

### Added & Improved
- **전투 손맛·리듬·보스·모드·비주얼 1~3단계 종합 업그레이드 (`PhysicPlayerCharacter.*`, `FlyingObjectBase.*`, `ObjectWaveSpawner.cpp`, `PhysicGameState.*`, `PhysicHUDWidget.*`, `PhysicSpriteFactory.*`, `PhysicStageScenery.*`)**:
  - **[1단계 손맛 혁신]**:
    - `0.085~0.095초` **타격 유지 프레임(Active Hit Window)** + `0.12초` **선입력 버퍼(Input Buffer)** 도입으로 타이밍 판정의 정직함과 연속 입력 반응성 대폭 개선
    - **헛스윙 리커버리(`0.13초`) + 적중 즉시 캔슬(Hit Cancel)** 구조로 단순 연타를 방지하고 정타 콤보 쾌감 극대화
    - **글로벌 월드 히트스톱(`SetGlobalTimeDilation`)** 적용으로 타격 순간 물체·파편 전체가 찰나 정지하는 묵직한 타격감 구현
    - 필살기(`[Q/L]`)를 류 콘셉트에 맞춘 **거대 푸른 파동권(Hadouken) 에너지탄 투사체**(`GetHadoukenSprite`)로 개편해 전 레인 물체를 가로지르며 연쇄 폭파
  - **[2단계 리듬·보스·모드]**:
    - BGM(`132 BPM`) 반박(`0.2273초`) 단위의 **리듬 싱크 스폰** 및 피버 타임 전용 **황금 러시** 고속 템포 적용
    - Wave 6+ 중장갑 보스에 **주먹 → 주먹 → 발차기 3연타 클라이맥스** 기믹(`BossArmorHitsRemaining`) 도입
    - **랭크 평가(`S+ / S / A / B / C`)** 및 ESC 메뉴 **챌린지 모드(랜덤 고속 변칙 패턴 + 1.5배 점수 보너스)** 토글 추가
  - **[3단계 비주얼 완성]**:
    - 스트리트 파이터 석양 도장 감성의 **스카이 그라데이션 백드롭** 및 고속 질주·피버 타임 **애니메 스타일 스피드 라인** 패럴랙스 레이어 추가

### Fixed
- **타격·연쇄 시 과도한 카메라 흔들림 및 줌 펀치 완화 (`Source/Physic/Private/PhysicPlayerController.cpp`)**:
  - `TriggerCameraImpact`의 가산 누적 방식을 비누적 `FMath::Max`로 변경해 연속 타격·볼링 연쇄 중 화면이 폭주 흔들리던 현상 제거
  - 최대 흔들림 진폭을 `~56 UU → ~4 UU` 수준(일반 타격 `1~2 UU` 미세 진동, Z축 65% 억제), 줌 펀치를 `최대 110 UU → 22 UU`로 절제하고 감쇠 속도를 `3.8 → 6.8`로 높여 예측 플레이 시야 안정성 확보

### Added
- **Unreal Engine 5.9 공식 Wasm (64-bit WebAssembly + WebGPU) 직접 빌드·패키징 파이프라인 구축 (`Config/DefaultEngine.ini`, `PackageWasmShipping.bat`, `PlayWasmGame.bat`)**:
  - Emscripten `6.0.10` SDK(`D:\emsdk`) 설치 및 UE 5.9 플랫폼 검증(`##PlatformValidate: Wasm VALID`) 완료
  - `Config/DefaultEngine.ini`에 `[/Script/WasmTargetPlatform.WasmTargetSettings]` 구성 (`PageTitle=Physic Smasher`, `StartMode=Click`, `bTargetMobileDeferredTier=False` 포워드 단일 티어 경량 쿠킹, `bInjectIsolationHeaders=True` 정적 호스트 COOP/COEP 서비스 워커 격리 지원)
  - `PackageWasmShipping.bat`으로 언리얼 C++ 본편(`Physic-Wasm-Shipping.wasm`, 9종 류 일러스트 포함)을 `Dist/Wasm/`에 직접 크로스 컴파일·쿠킹·Brotli(q11) 압축(`138.6 MB → 25.6 MB`) 패키징 완료 및 공식 `check_stage.py` 전 항목 통과(`0 findings`)
  - 로컬 COOP/COEP + Brotli + Byte-Range 테스트 실행기 `PlayWasmGame.bat` 추가

### Removed
- **별도 포팅했던 순수 HTML5/TypeScript 웹 버전(`Web/`, `PlayWebGame.bat`) 제거**: 언리얼 엔진 C++ 단일 코드베이스를 UE 5.9 Wasm으로 직접 웹 배포하는 구조로 일원화

### Changed
- **PC 버전 캐릭터를 스트리트 파이터 류 스타일 2D 격투 게임 일러스트 스프라이트로 전면 업그레이드 (`Content/Sprites/Character/Ryu_*.png`, `Source/Physic/Private/PhysicSpriteFactory.cpp`, `Source/Physic/Public/PhysicSpriteFactory.h`, `Source/Physic/Physic.Build.cs`, `Config/DefaultGame.ini`, `Source/Physic/Private/PhysicAutomationTests.cpp`)**:
  - 캡콤 2D 격투 게임 셀쉐이딩 일러스트 화풍의 **9종 전용 포즈**(`Stand`, `PunchMid`, `PunchLow`, `KickMid`, `KickLow`, `Crouch`, `Jump`, `Dodge`, `Stun`)를 `256×256` 투명 배경 RGBA PNG(총 `519 KB`, 발바닥 바닥선 정렬·그린 디스필 처리)로 제작 및 배치
  - `UPhysicSpriteFactory`에 `IImageWrapper` 기반 런타임 PNG 로더·캐시, 부드러운 일러스트 렌더링용 `TF_Bilinear` 필터링, 자세별 4프레임 생동감 모션(호흡·타격 런지·회피 청록 잔상·경직 흔들림/별) 합성 연동 및 프로시저럴 폴백 유지
  - `Config/DefaultGame.ini`에 `+DirectoriesToAlwaysStageAsUFS=(Path="Sprites/Character")`를 추가해 `Win64 Shipping` 패킹(`.pak`)에 일러스트 9종이 자동 포함되도록 구성 및 `PhysicEditor` 빌드·자동화 테스트 4종 전원 통과·`Win64 Shipping` 재패키징 완료

- **Web Edition을 엄격한 TypeScript(ES Modules) 기반으로 전면 전환 (`Web/tsconfig.json`, `Web/package.json`, `Web/src/types.ts`, `Web/src/audio.ts`, `Web/src/game.ts`, `Web/dist/*`, `Web/index.html`)**:
  - `strict: true`, `noImplicitReturns: true`, `noFallthroughCasesInSwitch: true` 설정 아래 모든 도메인 모델(`GameState`, `PlayerState`, `FlyingObject`, `WeaknessType`, `SfxType`, `HudElements` 등)을 `Web/src/types.ts`로 분리·강타입화
  - `PhysicWebAudio`(`Web/src/audio.ts`)와 메인 게임 엔진(`Web/src/game.ts`)을 순수 ES Module로 구성하고, 브라우저 호환성을 위한 `drawRoundedRect` 헬퍼 및 안전한 DOM 조회(`getRequiredElement<T>`) 적용
  - `npm run build` (`tsc -p tsconfig.json`)로 `Web/dist/`에 컴파일되며, `<script type="module" src="dist/game.js">`를 통해 번들러 없이 정적 호스팅 즉시 실행 가능 (런타임 전송량 약 `90.0 KB`)

### Added
- **정적 웹 배포용 HTML5 Canvas · Web Audio 에디션 (`Web/index.html`, `Web/style.css`, `Web/audio.js`, `Web/game.js`, `PlayWebGame.bat`)**:
  - 외부 라이브러리·서버 의존성 없이 총 **`82.9 KB`**(4개 정적 파일)만으로 PC·모바일 브라우저에서 즉시 실행되는 **Physic Smasher Web Edition** 구축 (GitHub Pages / Vercel / Cloudflare Pages / itch.io 정적 호스팅 바로 배포 가능)
  - UE5 본편의 핵심 게임플레이 1:1 이식: 결정론적 시드 기반 웨이브, 5종 비행 오브젝트(붉은 목재 상자·파란 드럼통·황금 수정·보라 지뢰·2단 복합 장갑 보스 + 웨이브별 후속 여유 간격 스케일링), 상/중/하단 구분 공격 자세 및 타격 고도, 2D 물리 파편 비산·볼링 연쇄 폭발, 피버 타임·필살기 충격파(`[Q/L]`), 웨이브 각성 특성 3종(`달인의 안목 / 기공 공명 / 금강불괴`), 1회성 인터랙티브 튜토리얼, AI 자동 시연(`[Tab]`), `localStorage` 커리어 저장
  - UE5 본편의 132 BPM 32마디 오리지널 격투 BGM(**Warrior's Stride**) 및 11종 프로시저럴 효과음을 Web Audio API로 심리스 무한 루프 이식 (피버 타임 피치 업·일시정지 부드러운 볼륨 덕킹 지원)
  - K/M/B 점수 축약, 실시간 플레이 타임(`TIME`), 하트 회복 이펙트, ESC 일시정지 메뉴(튜토리얼·BGM ON/OFF 토글), 모바일 터치 컨트롤 바 및 로컬 원클릭 실행기(`PlayWebGame.bat`) 제공

## [2026-12-13]

### Changed
- **Unreal Engine `5.9.0` 엔진 업그레이드 호환성 반영 및 전체 재빌드·경량 패키징 완료 (`Source/Physic.Target.cs`, `Source/PhysicEditor.Target.cs`, `Source/Physic/Physic.Build.cs`, `PackageWin64Shipping.bat`)**:
  - 타깃 빌드 설정을 UE 5.9 표준(`BuildSettingsVersion.V8`, `EngineIncludeOrderVersion.Unreal5_9`)으로 갱신
  - UE 5.9에서 `USoundWaveProcedural`의 `IAudioProxyDataFactory::CreateNewProxyData` 링크를 위해 `Physic.Build.cs`에 `AudioExtensions` 모듈 의존성 추가
  - `PackageWin64Shipping.bat`에서 `-nocompileuat`을 제거해 엔진 업데이트 시 `AutomationTool`이 자동 동기화되도록 개선
  - `PhysicEditor`, `ShaderCompileWorker`, `UnrealPak`, `AutomationTool`, `Physic Win64 Shipping` 전체 재빌드 및 자동화 테스트 4종 전원 통과 확인
  - UE 5.9 신규 쿠킹(단일 `PCD3D_SM5` 셰이더 + Oodle 고압축) 반영으로 글로벌 셰이더가 `62.37 MB → 3.99 MB`로 축소되어 최종 Win64 Shipping 패킹 용량이 **`408.38 MB → 352.95 MB`**(초기 `3.07 GB` 대비 **-88.5%**)로 추가 경량화

## [2026-12-05]

### Changed
- **Win64 배포 패킹 용량 86.7% 절감 (`3,072.79 MB → 408.38 MB`, `-2.66 GB`) (`PackageWin64Shipping.bat`, `Physic.uproject`, `Config/DefaultGame.ini`, `Config/DefaultEngine.ini`)**:
  - **배포 전용 경량 Shipping 패키징 스크립트 신설 (`PackageWin64Shipping.bat`)**: `Physic Win64 Shipping` + `-nodebuginfo -distribution -compressed` 적용으로 `Physic.pdb`(2,451.51 MB), Vulkan 디버그 검증 레이어(36.9 MB), `LastResort.ttf`(5.15 MB) 완전 제거 및 실행 파일 경량화(`316.68 MB → 156.16 MB`, `-50.7%`)
  - **Oodle 고압축(`Kraken / Optimal2`)·로컬라이제이션 축소(`ko/en`, `CJK`)·에디터 콘텐츠 제외 (`Config/DefaultGame.ini`)**: `Physic-Windows.ucas` 압축률 개선 및 불필요한 다국어·디버그 리소스 제거
  - **단일 셰이더 포맷(`DX11 + PCD3D_SM5`) & 3D 셰이더 퍼뮤테이션 비활성화 (`Config/DefaultEngine.ini`)**, 미사용 런타임 플러그인 15종(`NNERuntimeORT`, `WmfMedia`, `ElectraPlayer`, `ChaosCaching`, `OpenXR`, `ControlRig`, `IKRig` 등) 비활성화 (`Physic.uproject`)

## [2026-11-29]

### Fixed
- **프로시저럴 BGM이 약 1분 뒤 끊기던 GC 수거·언더플로우 버그 근본 수정 (`PhysicAudioSynth.cpp`)**:
  - `UAudioComponent`와 `USoundWaveProcedural`이 `TWeakObjectPtr`로만 보관되어 UE5의 약 60초 주기 가비지 컬렉션(GC) 시 수거되며 BGM이 멈추던 문제를 `TStrongObjectPtr` + `FWorldDelegates::OnWorldBeginTearDown` 자동 해제 구조로 해결
  - 오디오 스레드 `OnSoundWaveProceduralUnderflow` 콜백(`FCriticalSection` 동기화) + `bAlwaysPlay = true` + `EVirtualizationMode::PlayWhenSilent` + 4~6초 선행 버퍼링을 결합해 장시간 플레이나 프레임 드랍 중에도 끊김 없이 무한 루프 보장

### Fixed
- **8-bit 레트로 BGM 변주 구간 화성 불협·에코 간섭 수정 (`PhysicAudioSynth.cpp`)**:
  - 코드 전환 경계에서 이전 마디 음이 겹치던 2스텝 딜레이 에코를 제거하고, `A / A'`(`Am-F-C-G`)와 `B / B'`(`F-G-C-Am`, `F-G-C-G`) 전체 구간이 하나의 통일된 리듬 모티프와 100% 코드 구성음 강박 안착을 유지하도록 자연스럽게 재정비

- **BGM 재생 중단 원인 완전 제거 (`UPhysicLoopingBGMWave::OnGeneratePCMAudio` 전환, `PhysicAudioSynth.*`)**:
  - `QueueAudio`(내부 SPSC 큐)를 게임 스레드와 오디오 스레드에서 동시 호출하며 발생하던 간헐적 끊김을 제거하고, `USoundWaveProcedural` 전용 서브클래스 `UPhysicLoopingBGMWave::OnGeneratePCMAudio`가 오디오 렌더 스레드에서 직접 PCM을 순환 공급하도록 전면 교체 (`bLooping = true`, `bCanProcessAsync = true`, `Priority = 100.0f`, `TStrongObjectPtr`)

### Changed
- **스트리트 파이터 II(류 테마) 감성의 132 BPM 32마디 오리지널 격투 아케이드 BGM ("Warrior's Stride") 작곡 (`PhysicAudioSynth.cpp`, `PhysicAutomationTests.cpp`)**:
  - `132 BPM` / 32마디(`1,282,909` 샘플, `58.18초` 심리스 루프) 구성으로, 대역제한 아케이드 브라스 리드(`SmoothArcadeBrass`) + 쉼표와 옥타브 팝이 살아 있는 펑키 베이스 + 콜앤리스폰스 브라스 히트 + 섹션 시작 크래시 심벌·8마디 탐/스네어 필을 조합해 당당하고 웅장한 90년대 캡콤 격투 게임 감성 구현

- **32마디(약 55초) 다이내믹 140 BPM 레트로 아케이드 BGM ("Arcade Runner 32")으로 확장 개편 (`PhysicAudioSynth.cpp`, `PhysicAutomationTests.cpp`)**:
  - 단조로운 16마디 반복을 **32마디(`1,209,600` 샘플, `54.86초` 심리스 루프)**로 2배 확장하고, **[1] 메인 훅(8마디) → [2] 2성부 하모니 코러스(8마디) → [3] 워킹 베이스·아르페지오 브레이크다운 & 빌드업(8마디) → [4] 피날레 코러스(8마디)**의 뚜렷한 강약 전개 구현
  - `E7 → Am` 도미넌트 추진력, 마디 끝 워킹 베이스 연결음, 8마디 전환 드럼 필을 더해 안정된 정박 리듬을 유지하면서도 장시간 들어도 지루하지 않도록 개선

- **8-bit 레트로 BGM 리듬 안정화 (128 BPM 정박 4/4 그루브 전환, `PhysicAudioSynth.cpp`, `PhysicAutomationTests.cpp`)**:
  - 엇박(3-3-2 싱코페이션·2.5박 킥·뒷박 코드)을 모두 제거하고, `128 BPM`(16마디 `30.0초 / 661,500` 샘플) 기준 **1·3박 킥 / 2·4박 스네어·코드 / 정박 4·8분음표 멜로디**로 흔들림 없이 안정적인 리듬감 구현

- **순수 8-bit 레트로 칩튠(NES/패미컴 4채널) 144 BPM BGM ("Retro Dash 8-Bit")으로 전면 교체 (`PhysicAudioSynth.cpp`, `PhysicHUDWidget.cpp`)**:
  - 복잡하고 금속성 배음이 강하던 FM/MIDI 방식을 완전히 빼고, 대역제한 푸리에 펄스파(`SmoothRetroSquare` / `SmoothRetroPulse25`) + 순수 NES 삼각파 옥타브 베이스 + 레트로 4샘플 홀드 노이즈 스네어 + 은은한 2스텝 칩튠 에코로 구성된 경쾌하고 중독성 있는 144 BPM(`588,000` 샘플) 레트로 아케이드 테마 완성

- **스트리트 파이터 감성의 144 BPM 아케이드 격투 BGM ("Street Fighter Dojo")으로 재작곡 (`PhysicAudioSynth.cpp`, `PhysicAutomationTests.cpp`)**:
  - 144 BPM / 16마디(`588,000` 샘플, `26.67초` 심리스 무한 루프) 템포로 속도와 박진감을 살리되, 복잡한 잡음을 빼고 **히로익 FM 브라스·리드 + 8분음표 드라이빙 베이스 + 핵심 박자 파워코드 스탭 + 아케이드 록 드럼**의 명쾌한 4트랙 편성으로 반복 청취 시 질리지 않는 격투 게임 테마 완성
  - `LPAlpha = 0.65`(~4.8kHz) 밸런스 마스터링으로 아케이드 캐비닛 특유의 펀치감과 장시간 청취 편안함을 양립

- **심플하고 오래 듣기 편한 3악기 레트로 BGM ("Simple Dojo Breeze")으로 재작곡 (`PhysicAudioSynth.cpp`)**:
  - 복잡하던 다중 FM/아르페지오/노이즈 스네어 레이어를 덜어내고, 여백이 살아 있는 단순·명쾌한 **펜타토닉 멜로디 + 따뜻한 2박자 베이스 + 은은한 코드 패드 + 절제된 킥/림 펄스** 구성과 부드러운 2.6kHz 로우패스 마스터링으로 장시간 플레이에도 귀가 편안하도록 개편

- **프로시저럴 BGM을 90년대 레트로 MIDI / FM 음원(SoundBlaster OPL3 / 아케이드) 스타일로 전면 개편 (`PhysicAudioSynth.cpp`, `PhysicHUDWidget.cpp`)**:
  - 2-Operator FM 합성(`SynthFM2Op`)과 레트로 펄스파(`RetroPulse`)를 도입해 **90년대 FM 슬랩 베이스(GM #37), DX/OPL3 타인 스타카토 코드, 25% 펄스 칩튠 아르페지오, 열혈 FM 브라스 리드, 클래식 MIDI 탐탐(Tom-Tom) 턴어라운드 필**로 전면 재작곡 (`Dojo Spirit 1994`, 128 BPM / 16마디 30.0초 무한 루프)
  - 16-bit DAC 감성의 선명한 고음 질감(`LPAlpha = 0.78`)과 소프트 리미터를 적용해 레트로 MIDI 특유의 경쾌한 타격감을 살리면서 귀 피로를 방지

- **예측 플레이용 비행 시야·접근 공간 대폭 확장 (`PhysicPlayerController.*`, `PhysicTypes.h`, `PhysicStageScenery.cpp`)**:
  - 카메라 줌과 중심을 `BaseOrthoWidth = 860 → 1140`, `BaseCameraLocation = (120, 1100, 210) → (250, 1100, 275)`(16:9 가시 폭 `~1530 → ~2027 UU`, `X: -763 ~ +1263`)로 확장
  - 플레이어를 좌측 가장자리(`PlayerRunnerX = -510 → -620`)로, 스포너를 우측 경계 바깥(`SpawnerStartX = +945 → +1320`)으로 확장해 가시 접근 거리를 `1280 UU → 1768 UU`(**+38% 확장**, 후반 최고 배속에서도 약 1초, 초·중반 1.8~3.0초의 넉넉한 예측 시야 확보)
  - 확장된 시야에 맞춰 바닥 타일(`16 → 20장`), 원경 빌딩(`10 → 12채`), 고도 가이드 라인(`ScaleX 34 → 48`), 지반·접촉 라인 폭을 동기화해 좌우 빈 여백 제거

### Added
- **스코어 HUD 및 요약 패널 플레이 타임(`MM:SS`) 실시간 표시 추가 (`PhysicGameState.*`, `PhysicHUDWidget.*`, `PhysicAutomationTests.cpp`)**:
  - `APhysicGameState::FormatPlayTime(float Seconds)` 추가(`00:00`, `01:05`, 1시간 이상 `1:01:01`)
  - 우측 상단 스코어 카드에 실시간 `TIME MM:SS` 표시를 추가하고, `[ESC]` 일시정지 메뉴 및 게임오버 요약에도 누적 플레이 타임을 함께 노출
  - `Physic.UI.PauseMenuFlow` 자동화 테스트에 `FormatPlayTime` 경계값 검증 4건 추가

### Changed
- **점수 K/M/B 축약 포맷 및 아케이드 HUD 카드 리디자인·텍스트 넘침(Overflow) 근본 해결 (`PhysicGameState.*`, `PhysicHUDWidget.*`, `PhysicAutomationTests.cpp`)**:
  - **직관적 점수 축약 표시 (`APhysicGameState::FormatCompactScore`)**: `1,000 → 1K`, `1,500 → 1.5K`, `12,340 → 12.3K`, `2,350,000 → 2.35M`, `12,400,000 → 12.4M` 형태로 HUD 스코어·최고점수·타격/연쇄 보너스·일시정지·게임오버 요약 전체에 통일 적용
  - **아케이드 스타일 카드 UI 업그레이드 (`ApplyArcadeCardStyle`)**: 단순 단색 사각형을 둥근 모서리(`RoundedBox`) + 네온 컬러 외곽선 + 굵은 외곽선·드롭 섀도우 타이포그래피로 전면 개편하고, 우측 상단 스코어를 **`34pt` 대형 강조 숫자**와 상단 `SCORE / BEST` 헤더·구분선으로 배치해 시인성 극대화 (피버 타임 시 하단 카드 황금 네온 발광, 피드백 배너 비어 있을 때 자동 숨김)
  - **텍스트 패널 넘침 완벽 차단**: 모든 HUD 카드(좌측 체력·우측 스코어·상단 피드백 배너·튜토리얼 팝업·하단 피버 바)를 고정 크기에서 `USizeBox(Min/MaxDesiredWidth)` + `AutoSize` + `SetAutoWrapText(true)` + `ClipToBounds` 구조로 교체해 긴 웨이브·특성·피드백 문구도 패널 밖으로 절대 튀어나오지 않도록 개선
  - **자동화 테스트 검증 보강**: `Physic.UI.PauseMenuFlow`에 `FormatCompactScore` 경계값(`950`, `1K`, `1.5K`, `12.3K`, `1M`, `2.35M`, `12.4M`) 단언 테스트 7건 추가

## [2026-11-28]

### Added
- **반복 청취에도 질리지 않는 16마디 프로시저럴 챌린지 BGM ("Dojo Spirit") 및 BGM ON/OFF 옵션 구현 (`PhysicAudioSynth.*`, `PhysicPlayerController.*`, `PhysicGameState.*`, `PhysicSaveGame.h`, `PhysicHUDWidget.*`, `PhysicAutomationTests.cpp`)**:
  - **16마디(정확히 30.0초, 128 BPM, D Minor / Dorian) 4섹션 구성 (`A` 도장 그루브 → `A'` 하모니 도약 → `B` 영웅적 상승 코러스 → `C` 아르페지오 브릿지 & 턴어라운드 필)**:
    - 킥·스네어·절제된 소프트 하이햇·옥타브 드라이빙 베이스·따뜻한 로즈 일렉트릭 피아노 패드·반짝이는 펜타토닉 아르페지오·비브라토 리드 신스를 다중 트랙 합성
    - 귀 피로를 유발하는 고주파 치찰음을 막기 위해 1-Pole 로우패스 스무딩(`~3.5kHz`), `tanh` 소프트 리미터, 루프 경계 64샘플 제로크로싱 마이크로 페이드 적용
  - **실시간 심리스 스트리밍 & 동적 사운드 연출 (`TickBGM`)**:
    - `USoundWaveProcedural` + `UAudioComponent(bIsUISound=true)`로 1.5초 청크를 끊김 없이 순환 공급하며, **피버 타임** 시 약간의 피치/에너지 상승(`1.045x`), **일시정지·튜토리얼·게임오버** 시 부드러운 볼륨 덕킹(`0.10x`)을 자동 보간
  - **`[ESC]` 일시정지 메뉴 BGM ON/OFF 체크박스 & 영구 저장 (`UPhysicSaveGame::bBGMEnabled`)**:
    - 일시정지 메뉴에 `[옵션] 아케이드 챌린지 BGM 재생` 체크박스를 추가해 즉시 켜고 끌 수 있으며 설정이 세이브 파일에 영구 저장됨
  - **자동화 테스트 4종 확장**: `Physic.Audio.BGMProceduralSynth` 테스트를 신설해 30초(`661,500` 샘플) 길이, 적정 RMS 에너지, 클리핑 방지, 제로크로싱 시작을 검증하고 `Physic.UI.PauseMenuFlow`에 BGM 체크박스 토글 검증 추가

- **체력(하트) 회복 시 HUD 시각·청각 이펙트 추가 (`PhysicHUDWidget.*`, `PhysicGameState.cpp`, `PhysicAutomationTests.cpp`)**:
  - 복합 장갑 보스 격파 또는 `[금강불괴]` 웨이브 돌파로 하트가 회복되는 순간 좌측 상단 체력 UI에 1.35초간 다중 이펙트 출력:
    - 하트 텍스트 탄성 확대 팝(`RenderTransform` 스케일 펄스) + 민트/핑크 발광 + `(+1 ♥!)` 강조 표시
    - 체력 바(`HPBar`) 에메랄드 글로우 플래시 및 좌측 체력 패널 테두리 배경(`LeftPanelBorder`) 은은한 회복 광휘 플래시
    - 하트 패널 우측에 떠오르며 페이드아웃되는 플로팅 **`+1 ♥ HP 회복!`** 배지(`HPHealBadgeText`) 및 상승 톤 회복 효과음 추가
  - `Physic.UI.PauseMenuFlow` 자동화 테스트에 피격 → 회복 시 `HUD->IsHealEffectActive()` 활성화 단언 검증 추가

### Changed
- **앉아 펀치·앉아 발차기 하단 공격 자세 및 타격 이펙트 고도 분리 (`PhysicSpriteFactory.cpp`, `PhysicPlayerCharacter.cpp`)**:
  - **하단 자세 명확화 (`BuildCharacterFrameSprite`)**: 기존 앉아 펀치가 상향 어퍼컷(`TargetY=44`)으로 서기 펀치(`47`)보다 오히려 높게 뻗어 상·하단 구분이 안 되던 문제를 수정해, 깊게 앉은 자세(`HipY=93, ChestY=73, HeadY=53`)에서 바닥 높이를 가르는 **하단 로우 스트레이트(`TargetY=84`)** 및 **하단 로우 스윕 킥(`KickTargetY=102`)**으로 전면 개편
  - **타격 이펙트 고도 동기화 (`AttackSlashSprite`)**: 항상 중단(`RelZ=95`)에 고정되던 주먹·발차기 타격 이펙트를 자세별로 분리해 앉아 공격 시 바닥 바로 위 하단 높이(`RelZ=12 / 10`), 서기 시 중단(`95`), 점프 시 상단(`115`)에서 정확히 터지도록 개선

- **2단 복합 장갑 보스(`BossArmored`) 후속 스폰 간격 웨이브별 동적 스케일링 (`ObjectWaveSpawner.cpp`)**:
  - `BossArmored` 등장 직후 후속 오브젝트 간격(`BossFollowupDelay`)을 초반(`Wave 3`)에는 **`1.35초`**로 넉넉히 보장해 1타 주먹(`[J]`) → 2타 발차기(`[K]`) 연계를 편하게 익히도록 하고, 후반(`Wave 4 → 7+`)으로 갈수록 웨이브당 `0.16초`씩 점진 단축(`최소 0.65초`)해 후반부 긴장감을 유지하도록 개선

- **2D 카메라 프레이밍 및 플레이 영역 전체 화면 폭 활용 개선 (`PhysicPlayerController.*`, `PhysicTypes.h`, `PhysicPlayerCharacter.cpp`)**:
  - **좌우 빈 여백 제거 및 가시 비율 확대**: 기존 `BaseOrthoWidth = 1460`에서 16:9 뷰포트 실제 가시 폭이 `~2595 UU`로 과도하게 줌아웃되어 좌측(26%)·우측(14%)에 넓은 빈 공간이 생기고 물체가 화면 안쪽에서 갑자기 나타나던 문제를 해결
  - **화면 전체 폭(약 90%) 비행 구간 확보**: `BaseOrthoWidth = 860.0f`, `BaseCameraLocation = (120, 1100, 210)`(실제 가시 X: `-645 ~ +885`)로 프레이밍을 꽉 차게 조정하고, 캐릭터를 화면 좌측 가장자리(`-530 ~ -420`, 좌측 약 8~15%)에 배치했으며, 스포너(`SpawnerStartX = +945`)가 화면 우측 경계 바깥에서 자연스럽게 진입해 화면 끝에서 끝까지 넓은 비행 시야를 사용하도록 개선 (줌 펀치 강도도 새 OrthoWidth에 맞춰 비례 보정)

- **튜토리얼 팝업을 1회성 인터랙티브 일시정지 방식으로 개편 (`PhysicPlayerController.*`, `PhysicHUDWidget.cpp`, `PhysicAutomationTests.cpp`)**:
  - **최초 1회 등장 시 화면 일시정지 → 키 입력 즉시 실행·재개 (`UpdateInteractiveTutorial`, `TriggerTutorialPopupForWeakness`, `DismissTutorialPopup`)**: 매 물체마다 팝업이 반복 출력되던 방식을 제거하고, 약점 유형(`PunchOnly`, `KickOnly`, `FreeHit`, `HazardUnbreakable`, `BossArmored`)별로 타격/회피 스윗스팟(`DeltaX 75~240 UU`)에 **최초 1회** 진입할 때만 게임을 일시정지(`SetPause(true)`)하며 중앙 팝업 카드를 표시
  - **입력 즉시 동작 연계 및 재출력 영구 차단 (`ShownTutorialMask`)**: 안내된 키(`J/좌클릭`, `K/우클릭`, `W/Space`, `S`, `Shift/A`, 또는 스킵 `Enter`)를 누르면 즉시 일시정지가 해제되면서 해당 공격·회피 동작이 바로 실행되며, 한 번 안내된 유형은 이후(재시작 포함) 다시 출력되지 않음 (`-AutoDemo` 자동 시연 중에는 멈추지 않도록 자동 건너뜀)
  - **숙련자용 튜토리얼 ON/OFF 체크박스 옵션 추가 (`PhysicSaveGame.h`, `PhysicGameState.*`, `PhysicHUDWidget.*`, `PhysicPlayerController.*`)**: `[ESC]` 일시정지 메뉴 내에 `UCheckBox`(`[옵션] 초반 1회 튜토리얼 팝업 표시 (숙련자는 체크 해제)`)를 배치하고 `UPhysicSaveGame::bTutorialPopupsEnabled`에 영구 저장하여 체크 해제 시 이후 플레이에서도 튜토리얼 팝업이 뜨지 않도록 지원
  - **자동화 테스트 검증 보강 (`Physic.UI.PauseMenuFlow`)**: 평상시 팝업 미노출, 최초 `PunchOnly` 조우 시 일시정지·팝업 노출, 해제 후 동일 유형 재출력 차단, 체크박스 해제 시 미조우 유형(`KickOnly`) 차단까지 전체 생명주기 단언 검증 추가

## [2026-11-26]

### Added
- **초반 실시간 튜토리얼 팝업 카드 구현 (`PhysicHUDWidget.*`, `PhysicAutomationTests.cpp`)**:
  - 상단 중앙 하부에 비간섭형(`SelfHitTestInvisible`) 튜토리얼 팝업 카드(`TutorialPopupBorder`, `TutorialTitleText`, `TutorialKeyText`)를 추가해 `Wave 1~2` 전 구간 및 `Wave 3` 복합 장갑 보스 접근 시 가장 가까운 물체의 약점·고도에 맞춘 실시간 조작 가이드를 자동 출력
  - **약점/고도별 색상·키 연동 안내**: 붉은 상자(`주먹 [J/좌클릭]`), 푸른 드럼(`발차기 [K/우클릭] 연쇄 폭파`), 황금 크리스탈(`주먹/발차기 만능`), 보라 가시 기뢰(`상단 [S] 숙이기 / 하단 [W/Space] 점프 / 중단 [Shift/A] 회피`), 2단 복합 장갑 보스(`1타 주먹 [J] → 2타 발차기 [K]`) + 상/하단 레인 진입 시 점프/숙이기 접두 안내 자동 결합 (`Wave 4+`, 일시정지, 게임오버 시 자동 숨김)
  - `Physic.UI.PauseMenuFlow` 자동화 테스트에 Wave 1 시작 시 튜토리얼 팝업 표시(`IsTutorialPopupVisible`) 및 `[J]` 키 안내 문구 검증 추가

### Changed
- **초반 완화·후반 가속 점진적 난이도 곡선(Progressive Difficulty Curve) 재조정 (`PhysicGameState.*`, `ObjectWaveSpawner.cpp`, `PhysicPlayerCharacter.cpp`, `FlyingObjectBase.cpp`, `PhysicAttributeSet.cpp`, `PhysicHUDWidget.cpp`, `PhysicAutomationTests.cpp`)**:
  - **웨이브별 점진적 속도·패턴 상승 (`ObjectWaveSpawner.cpp`, `PhysicGameState.cpp`)**:
    - `Wave 1 (0~20초)`: 쾌적한 워밍업 — 기본 속도 `600 UU/s`, 첫 스폰 `1.0초`, 여유 있는 간격(`0.78~0.95초`), 가시 기뢰 및 복합 장갑 미등장으로 주먹·발차기 리듬에 편하게 적응
    - `Wave 2 (20~40초)`: 중반 전환 — `BaseSpeed`가 웨이브당 `+45 UU/s`씩 상승(`645 UU/s` + 글로벌 배속), 상·중·하 자세 전환과 예고된 가시 기뢰 본격 등장
    - `Wave 3+ (40초+)`: 본격 가속 — 중장갑 보스 코어(`0.84x` 속도, 1타 넉백 `+260 UU`) 및 포물선/바운스 궤적 해금, 상한 `1000 UU/s` × 최대 글로벌 배속 `2.05배`(최소 스폰 간격 `0.24초`)까지 점진적으로 강해지는 아케이드 곡선 완성
  - **공정한 전투 판정·생존력·피버 밸런스**:
    - 최대 체력 `6 HP`, 피격 무적 `0.75초`, 약점 불일치 경직 `0.22~0.25초`, 회피 무적/쿨다운 `0.40s / 0.50s`, 전방 사거리 `300 UU` / `PERFECT 66 UU` / 수직 허용 `105 UU`로 인간 플레이어 반응에 맞게 정밀 조정
    - 피버 충전 `PERFECT 8.5% / GREAT 5.5% / 연쇄 6.5% / 저스트 회피 13%`, 지속 시간 `6.5초`, 필살기 소모 `50% / 쿨다운 3.2초`로 조정하되 **필살기 자가 재충전 차단(`bGrantFever=false`)은 그대로 유지**

- **아케이드 난이도 상향 및 필살기 무한 충전 루프 제거 (`PhysicGameState.*`, `ObjectWaveSpawner.cpp`, `PhysicPlayerCharacter.cpp`, `FlyingObjectBase.cpp`, `PhysicAttributeSet.cpp`, `PhysicHUDWidget.cpp`, `PhysicAutomationTests.cpp`)**:
  - **필살기(`Q`/`L`) 자가 재충전 루프 차단 및 소모·쿨다운 강화**: `TriggerUltimateBlast`가 `RegisterSuccessfulHit(..., bGrantFever = false)`를 전달해 광역 격파로 피버 게이지가 즉시 되돌아오던 문제를 해결하고, 필살기 소모량 `50% -> 60%`, 쿨다운 `1.8초 -> 4.5초`로 상향
  - **피버 게이지 충전량 및 지속 시간 하향**: 단일 적중 `PERFECT 10% -> 6.5%`, `GREAT/GOOD 6.5% -> 4.0%`, 연쇄 폭파당 `9.0% -> 4.5%`, 저스트 회피 `15.0% -> 10.0%`, 지속 시간 `7.0초 -> 6.0초`, 기공 공명 특성 보너스 `+15%(상한 1.60x) -> +10%(상한 1.40x)`로 조정
  - **비행 속도·스폰 템포·웨이브 패턴 대폭 강화**: 기본 비행 속도 `650(상한 900) -> 760 UU/s(상한 1080, 웨이브당 +38)`, 첫 스폰 지연 `0.95초 -> 0.70초`, 최소 스폰 간격 `0.30초 -> 0.22초`, 웨이브 주기 `20초 -> 18초`, 글로벌 배속 `1.85x -> 2.15x` 상향. Wave 1부터 가시 기뢰 및 상·중·하 자세 전환을 도입하고 Wave 2에서 복합 장갑과 포물선/바운스 궤적이 조기 등장하도록 개편
  - **엄격한 3단 자세 판정 및 생존력 긴장감 강화**: 최대 체력 `6 -> 5 HP`, 피격 후 무적 `0.75초 -> 0.50초`, 약점 불일치 경직 `0.20~0.24초 -> 0.28~0.32초`, 회피 무적/쿨다운 `0.40s/0.48s -> 0.34s/0.60s`, 전방 사거리 `310 -> 275 UU`, PERFECT 윈도우 `70 -> 56 UU`, 보스 1타 넉백 `265 -> 225 UU`(`0.90x` 감속)로 조정하고 서 있는 상태에서 하단 물체까지 맞던 자동 허용을 제거해 숙이기(`S`)·점프(`W`) 조작의 중요도 강화
  - **자동화 테스트·30초 실측 검증 완료**: `Physic.UI.PauseMenuFlow`에 `5 HP`, 3연쇄 `~20%` 충전, 필살기 `bGrantFever=false` 비충전 검증을 추가해 3종 자동화 테스트 전원 통과 및 30초 `-AutoDemo` 실측에서 첫 피버 `8.8초 -> 16.7초`, 30초 필살기 `5회 -> 1회`, 체력 `6/6 -> 3/5`, 회피 `3회`, 경고/에러 `0건` 확인

- **캐릭터 맨발 조형·발목 스탭 개선 및 날아오는 물체 5종·이펙트 그래픽 고해상도(128×128) 업그레이드 (`PhysicSpriteFactory.cpp`, `PhysicAutomationTests.cpp`)**:
  - **해부학적 맨발 렌더러(`DrawBareFoot`) 및 발목 스탭 자연화**:
    - 기존 5개 원형 캡슐 연결로 발이 둥글게 말리거나 꺾여 보이던 문제를 국소 발바닥 좌표계(`(u, v)`) 기반 단일 패스 해부학 SDF 렌더러로 전면 교체하여, 평평하게 지면에 밀착되는 발바닥·은은한 족궁(아치)·둥근 뒤꿈치·경사진 발등·엄지발가락·복사뼈 하이라이트를 구현
    - 바지 밑단(`BuildTornPantChain`)의 발목 여유(`CuffDist: 6.4 -> 7.8px`)를 확보해 발목이 바지에 파묻히지 않도록 개선하고, `Standing` 4프레임 발목 앞뒤 스탭의 과도한 수직 기울기(`~5px`)를 자연스러운 체중 이동 각도(`~2.2px / ~9°`, 평발 하단 `Y=123.5` 고정)로 교정
  - **날아오는 물체 5종 128×128 셀쉐이딩 픽셀아트 리디자인 (`GetFlyingObjectSprite`, `Spr_FlyingObj_V2_*`)**:
    - **주먹 약점(`PunchOnly`)**: 4단 가로 판자·나뭇결 음영·대각선 X자 목재 보강대·4모서리 강철 브래킷/리벳·중앙 붉은/황금 너클 인장이 새겨진 도장 격파 목재 상자
    - **발차기 약점(`KickOnly`)**: 8방향 강철 트레드/돌기·브러시드 스틸 베벨 림·4방향 터빈 스포크·리벳·중앙 청록 플라즈마 코어 및 반사 화살표(`>>`)가 포함된 강철 키네틱 드럼
    - **피버 만능 타격(`FreeHit`)**: 8각 다면체 2면 명암 커팅 황금 기공 크리스탈 스타 코어
    - **2단 복합 중장갑 보스(`BossArmored`)**: 황금/블랙 해저드 트림·4분할 붉은 강철 장갑 플레이트·빛나는 균열 이음새·코너 리벳 내부에 푸른 반사 코어가 드러나는 중장갑 메카 코어
    - **파괴 불가 위험물(`HazardUnbreakable`)**: 8방향 입체 삼각 금속 가시·3톤 구면 음영 기뢰 본체·적도 리벳 밴드·중앙 적색 X 경고 코어
  - **타격 이펙트·오라 링·파편 그래픽 동반 개선 (`GetAttackSlashSprite`, `GetAuraRingSprite`, `GetFragmentSprite`)**:
    - 주먹 임팩트(128×128 8방향 화염 버스트) / 발차기 아크(128×128 청록 소닉 초승달 충격파 + 스피드 라인), 4분할 방사형 에너지 아크 오라 링(128×128), 4종 3톤 비대칭 입체 파편 조각으로 시각적 통일감 강화

### Added
- **날아오는 물체·이펙트 V2 스프라이트 자동화 테스트 추가 (`Physic.Art.FlyingObjectSpritesV2` in `PhysicAutomationTests.cpp`)**: 5종 약점 물체(`Spr_FlyingObj_V2_*`), 주먹/발차기 타격 이펙트, 오라 링, 4종 파편의 생성 및 `BakedRenderData` 무결성 자동 검증

### Verified
- **에디터 빌드 · 자동화 테스트 3종 · Win64 재패키징 및 인게임 실화면 캡처 검증 완료 (`ExitCode=0`)**:
  - `BuildEditor.bat` 컴파일/링크 성공 (`0 errors`) 및 `Automation RunTests Physic` (`Physic.Art.CharacterSpriteV3`, `Physic.Art.FlyingObjectSpritesV2`, `Physic.UI.PauseMenuFlow`) 전부 `Success` 통과
  - `PackageWin64Release.bat` Win64 독립 배포 빌드(`BUILD SUCCESSFUL`) 후 `PlayDemoShowcase.bat` 실행 및 1600×900 인게임 실화면·발 확대 캡처로 발바닥 지면 밀착과 128×128 신규 오브젝트 렌더링 확인

## [2026-11-08]

### Changed
- **게임 난이도 적정 밸런싱 재조정 — 피버 게이지 충전량 하향 및 비행 속도·스폰 템포 상향 (`PhysicGameState.*`, `ObjectWaveSpawner.cpp`, `PhysicPlayerCharacter.*`, `FlyingObjectBase.cpp`, `PhysicAttributeSet.cpp`, `PhysicHUDWidget.cpp`, `PhysicAutomationTests.cpp`)**:
  - **피버 게이지 충전량 및 빈도 적정화 ("게이지가 너무 많이 차는 현상" 해소)**:
    - 주먹/발차기 단일 적중 시 피버 충전량을 `PERFECT 18% -> 10%`, `GREAT/GOOD 13% -> 6.5%`로 하향하고, 볼링 연쇄 폭파(`RegisterChainDestruction`)당 충전량을 `20% -> 9%`로 대폭 하향하여 1회 발차기 연쇄로 즉시 피버 100%에 도달하던 문제를 해결
    - 저스트 회피(`RegisterJustDodge`) 충전량 `24% -> 15%`, 피버 지속 시간 `8.5초 -> 7.0초`, 웨이브 특성(기공 공명) 충전 보너스 `+20%(상한 1.80x) -> +15%(상한 1.60x)`로 조정
    - GAS 충격파 필살기(`ExecuteUltimateAbilityInternal`, `Q`/`L`) 발동 최소 게이지 및 소모량을 `40% -> 50%`로 정상 복구하고 안내 배너 및 Auto-Demo 임계값(`42% -> 52%`) 연동
  - **날아오는 물체 비행 속도 및 스폰 템포 상향 ("비행 속도가 너무 느린 현상" 해소)**:
    - 기본 비행 속도(`BaseSpeed`)를 기존 지나치게 느렸던 `520 UU/s(상한 700)`에서 경쾌한 아케이드 템포인 `650 UU/s(상한 900, 웨이브당 +28 UU/s)`로 상향
    - 첫 스폰 대기 시간(`1.35초 -> 0.95초`) 및 최소 스폰 간격(`0.42초 -> 0.30초`)을 단축하고, Wave 1~3+ 각 패턴의 스폰 딜레이를 `0.70~0.95초`(도미노 `0.36~0.40초`)로 재조정하여 경쾌한 타격 리듬감 회복
    - 웨이브 주기(`24초 -> 20초`) 및 글로벌 스크롤 속도 상승 계수(`0.0045/1.45x -> 0.008/1.85x`)를 조정하여 점진적 몰입도 강화
  - **생존력 및 판정 스윗스팟 미세 조정**:
    - 플레이어 최대 체력을 과도했던 `8 HP -> 6 HP`로 조정 (HUD, AttributeSet 연동)
    - 피격 후 무적 시간(`1.0초 -> 0.75초`), 약점 불일치 경직 시간(`0.16~0.20초 -> 0.20~0.24초`), 전방 타격 사거리(`340 -> 310 UU`), PERFECT 판정 윈도우(`80 -> 70 UU`), 회피 지속/쿨다운(`0.40s / 0.48s`), 2단 복합 장갑 1타 넉백 거리(`+310 -> +265 UU`, 속도 감속 `0.72x -> 0.82x`)를 적정 밸런스로 정밀 조정
  - **자동화 테스트 검증 보강 (`Physic.UI.PauseMenuFlow` in `PhysicAutomationTests.cpp`)**:
    - 초기 체력 `6 HP`, 1타 PERFECT + 3연쇄 타격 시 피버 게이지가 즉시 100%가 되지 않고 `~37%`로 적정 충전됨을 단언 검증하는 테스트 케이스 추가

- **캐릭터 외형 및 기본 스탭을 스트리트 파이터 류 V3 스타일로 리디자인 (`PhysicSpriteFactory.cpp`, `PhysicAutomationTests.cpp`)**:
  - **클래식 류 실루엣·팔레트 및 단일 패스 도트 렌더링 (`BuildCharacterFrameSprite`)**: 웜 태닝 피부와 미표백 민소매 도복(V넥 노출 가슴·두꺼운 흰 깃·어깨 찢김 제거로 매끄러운 삼각근 표현), 이마 위를 가로지르는 붉은 하치마키 및 휘날리는 두 가닥 리본, 뾰족한 헤어와 구레나룻, 양 갈래로 늘어진 검은 띠(`Obi`), 손바닥 피부가 드러나는 붉은 오픈핑거 파이터 글러브(`DrawRyuGlove`), 3단 찢김 밑단 바지(`BuildTornPantChain`) 및 단일 패스 맨발(`DrawBareFoot`) 구현
  - **전방(`+X`) 정렬 제자리 발목 앞뒤 스탭(Anchored Ankle-Rocker Step, 4프레임 `10 FPS`)**: `Standing` 자세에서 양발이 교차 이동하지 않고 제자리에 고정된 상태에서 발목만 앞뒤(`L 뒤꿈치↑ / R 발끝↑` ↔ `양발 착지` ↔ `L 발끝↑ / R 뒤꿈치↑`)로 꺾어 밟는 가라테 스탭으로 교체하고, 모든 자세(`Standing`, `Punch`, `Kick`, `Crouching`, `Jumping`, `Dodging`, `Stunned`)에서 왼발·오른발 모두 전방(`+X`)을 향하도록 통일
  - **가슴~턱 앞 가라테 하이 가드 & 이음새 제거**: 카메라측 상완·팔뚝이 허리띠를 가리지 않도록 턱/가슴 높이 콤팩트 가드로 재배치하고, 지상 자세에서는 도복 밑단(`Skirt`)이 골반 위를 덮도록 레이어 순서를 조정하며 거리 정규화 삼각형 래스터라이저(`DrawTriangleFilled`)로 V넥 외곽선 두께 개선
  - **플립북 캐시 버전 갱신 (`GetCharacterFlipbook`)**: 캐릭터 스프라이트/플립북 캐시 키를 `V3`(`FB_Char_V3_*`, `Spr_Char_V3_*`)로 갱신하고 `Standing` 재생 속도를 `10.0 FPS`로 조정

### Added
- **캐릭터 V3 스프라이트 자동화 테스트 추가 (`Physic.Art.CharacterSpriteV3` in `PhysicAutomationTests.cpp`)**: 5종 자세 및 주먹/발차기 공격 조합의 V3 플립북 키프레임 수(4), FPS(`10.0`/`11.0`/`16.0`), 스프라이트 및 `BakedRenderData` 무결성 자동 검증
- **`[ESC]` 일시정지 메뉴(Pause Menu) 구현 및 게임오버 종료 버튼 추가 (`PhysicPlayerController.*`, `PhysicHUDWidget.*`, `PhysicAutomationTests.cpp`)**:
  - **`[ESC]` 토글 일시정지 및 포커스 복원 (`TogglePauseMenu`, `SetPauseMenuOpen`, `ApplyInputModeForMenuState`)**: 게임 진행 중(또는 일시정지 중) `[ESC]` 입력 시 `bExecuteWhenPaused` 바인딩과 `UPhysicHUDWidget::NativeOnPreviewKeyDown`이 이중 토글 없이 연동되어 월드를 안전하게 일시정지(`SetPause`)하고 마우스 커서를 표시하며, 메뉴를 닫을 때 게임 뷰포트로 키보드 포커스를 자동 복원
  - **일시정지 메뉴 4종 액션 (`PauseOverlay` / `PauseMenuPanel`)**:
    - **RESUME (게임 계속하기)**: 현재 상태로 즉시 복귀
    - **RESTART (게임 다시 시작)**: 일시정지 해제 후 라운드 즉시 초기화 재시작
    - **AI AUTO DEMO ON/OFF (AI 자동 시연 전환)**: 메뉴 내에서 수동 조작 / AI 자동 시연 모드 즉시 전환
    - **QUIT GAME (게임 종료)**: 커리어 세이브 데이터(`SaveCareerData`) 저장 후 안전 종료 (게임오버 모달에도 `QUIT GAME` 버튼 추가)
  - **언리얼 자동화 테스트 추가 (`Physic.UI.PauseMenuFlow`)**: `[ESC]` 일시정지 열기/해제(Resume), AI 시연 토글, 일시정지 상태에서의 Restart 초기화 및 UI 키 입력 처리를 자동 검증

### Fixed
- **캐릭터 발바닥 공중 부양 현상 수정 및 바닥 착지 정렬 (`PhysicPlayerCharacter.cpp`, `PhysicSpriteFactory.cpp`, `PhysicAutomationTests.cpp`)**:
  - **스프라이트 수직 오프셋(`SpriteRelZ`) 교정**: 기존 `SpriteRelZ = 52.0f`에서 128x128 캔버스 하단 발바닥(`Y=124..125`)이 지면(`World Z = 0`)보다 `~7.4 UU` 위로 떠 보이던 문제와 `Crouching` 시 `28.0f`로 과도하게 땅에 묻히던 문제를 `GroundedSpriteRelZ = 43.0f` 통일로 해결해 모든 지상 자세에서 발바닥 외곽선이 바닥 상단 네온 라인(`World Z ≈ 0`)에 정확히 접촉하도록 정렬 (`StanceAuraSprite` Z 오프셋 `52 -> 44` 조정 포함)
  - **평발 착지 발목 좌표 통일 (`Y=118 -> 119`)**: `Punch`, `Kick` 축발, `Crouching`, `Dodging`, `Stunned` 및 `Standing` 평발 프레임(`F1`/`F3`)의 발목 Y 좌표를 `119.0f`로 맞춰 뒤꿈치·앞꿈치 모두 동일한 바닥 수평선에 밀착되도록 보정
  - **착지 정밀도 자동화 검증 추가**: `Physic.UI.PauseMenuFlow` 테스트에서 캐릭터 기본 착지 상태의 발바닥 월드 Z가 바닥 표면 범위(`-2.5 .. +0.5 UU`)에 위치하는지 자동 검증
- **패키징 런타임 Ensure 지연·경고 제거 및 포물선 물리/Auto-Demo AI 안정화 (`Config/DefaultGame.ini`, `Config/DefaultEngine.ini`, `PhysicPlayerController.cpp`, `FlyingObjectBase.cpp`, `PhysicFragmentActor.cpp`, `PhysicGameState.cpp`, `PhysicPlayerCharacter.*`, `PlayDemoShowcase.bat`, `PlayStandaloneGame.bat`)**:
  - **초기화 Ensure 지연(`8.77s`) 및 에셋 스캔 경고 제거**: `Config/DefaultGame.ini`의 `GameFeatureData` 규칙을 `bIsEditorOnly=True`로 수정해 패키징 런타임에서 에디터 전용 클래스 스캔 Ensure 오류를 제거하고 엔진 초기화 시간을 `13.93초 -> 3.36초`로 단축, `+GameplayCueNotifyPaths="/Game/GameplayCues"` 설정 추가로 GAS 전체 경로 스캔 경고 제거
  - **렌더러/물리/CDO 경고 전면 소거**: `DefaultEngine.ini` 및 `PhysicPlayerController.cpp`의 반투명 정렬 CVar 오타(`r.TranslucencySortPolicy` → `r.TranslucentSortPolicy`, deprecated `r.DefaultFeature.AntiAliasing` 제거)를 수정하고, `FlyingObjectBase` / `PhysicFragmentActor` 비시뮬레이션 구체 컴포넌트의 불필요한 `SetConstraintMode` 호출(`110건`의 static constraint 경고)과 `APhysicGameState` CDO 생성자 내 월드 조회(`No world was found`) 경고를 제거하여 `Physic.log` 경고·에러 **0건** 달성
  - **포물선(`EFlyingTrajectory::Parabolic`) 고도 보정**: 완화된 비행 속도(`520 UU/s`)에서도 궤적 최고점이 카메라 상단(`Z=1339`)으로 벗어나지 않고 목표 레인 안쪽(`PeakZ <= 475 UU`)으로 깔끔하게 떨어지도록 속도 독립적 중력/초속도 공식으로 개선
  - **`-AutoDemo` AI 및 실행 배치 스크립트 개선**: 피버 필살기 발동 임계값을 `55% -> 42%`로 하향 조정하고, 이미 통과한 위험물이 후속 타겟 공격을 가로막지 않도록 위험물·타겟 스캔을 분리했으며, `LogPhysicAutoDemo` 주기 텔레메트리 및 자동 테스트용 `-AutoTestSeconds=<N>` 정상 종료 옵션을 추가하고 `PlayDemoShowcase.bat` / `PlayStandaloneGame.bat`가 패키징된 `Dist\Windows\Physic.exe`를 우선 실행하도록 갱신

### Verified
- **류 V3 바닥 착지 보정 후 에디터 빌드 · 자동화 테스트 · Win64 패키징 실화면 확인 완료 (`ExitCode=0`)**:
  - `BuildEditor.bat` 컴파일/링크 성공 및 `Automation RunTests Physic`(`Physic.Art.CharacterSpriteV3`, `Physic.UI.PauseMenuFlow` 착지 검증 포함) `Success` (`EXIT CODE: 0`) 통과
  - `PackageWin64Release.bat` 재패키징(`BUILD SUCCESSFUL`) 후 `Physic.exe -AutoDemo` 실행(`Score=5,409`, `HP=8/8`, `ExitCode=0`) 및 실제 인게임 프레임 캡처로 양발 바닥 접촉 확인
- **류 V3 에디터 빌드 · 자동화 테스트(`Physic.*`) · Win64 패키징 스모크 테스트 통과 (`ExitCode=0`)**:
  - `BuildEditor.bat`(`PhysicEditor Win64 Development`) 컴파일/링크 성공 (`0 errors`)
  - `UnrealEditor-Cmd.exe -game -NullRHI -ExecCmds="Automation RunTests Physic; Quit"` 실행 결과 `Physic.Art.CharacterSpriteV3` 및 `Physic.UI.PauseMenuFlow` 모두 `Success` (`EXIT CODE: 0`) 확인
  - Win64 재패키징(`PackageWin64Release.bat` -> `Dist/Windows/Physic.exe`, `BUILD SUCCESSFUL`) 후 15초 `-AutoDemo` 런타임 검증(`Score=10,989`, `HP=8/8`, `Combo=15`, `Chains=8`, `Warning/Error/Ensure=0건`, `ExitCode=0`) 통과
- **`Physic.UI.PauseMenuFlow` 자동화 테스트 & 재패키징 스모크 테스트 통과 (`ExitCode=0`)**:
  - `UnrealEditor-Cmd.exe -game -NullRHI -ExecCmds="Automation RunTests Physic.UI.PauseMenuFlow; Quit"` 실행 결과 `Test Completed. Result={Success}` (`EXIT CODE: 0`) 확인
  - 일시정지 메뉴 반영 후 Win64 재패키징(`Dist/Windows/Physic.exe`) 및 12초 `-AutoDemo` 스모크 테스트(`Score=7,929`, `HP=8/8`, `ExitCode=0`) 통과
- **`Dist\Windows\Physic.exe -AutoDemo -AutoTestSeconds=58` 자동 플레이 통합 검증 통과 (`ExitCode=0`)**:
  - Wave 1(워밍업) → Wave 2(`PERK Lv.1 [사거리 +12%]`) → Wave 3(`BOSS WAVE`, `PERK Lv.2 [피버 +20%]`)까지 58초 연속 자동 플레이를 **무피격(HP 8/8)**, **77 콤보**, **69,933점**, **47 볼링 연쇄 격파**, **피버 발동 3회**, **충격파 필살기 4회**, **런타임 Warning/Error/Ensure 0건**으로 검증 완료

## [2026-11-07]

### Changed
- **전반적인 게임 난이도 완화 및 단계적 웨이브 밸런싱 개선 (`ObjectWaveSpawner.cpp`, `PhysicGameState.*`, `PhysicPlayerCharacter.*`, `FlyingObjectBase.cpp`, `PhysicAttributeSet.cpp`)**:
  - **비행 속도 및 스폰 템포 완화**: 초기 기본 비행 속도를 `720 -> 520 UU/s`로 낮추고, 글로벌 배속 상승 폭을 `2.25x -> 1.45x` 상한으로 완화했으며 최소 스폰 간격을 `0.22초 -> 0.42초`(웨이브 주기 `18초 -> 24초`)로 넓혀 눈으로 보고 여유 있게 반응할 수 있도록 조정
  - **웨이브별 기믹 순차 해금 커브 도입**: `Wave 1`에서는 가시 위험물·2단 복합 장갑·변칙 궤적을 배제하고 기본 주먹(`J`)/발차기(`K`) 볼링 연쇄만 편안하게 익히도록 구성, `Wave 2`에서 자세 전환 및 예고된 회피 장애물 등장, `Wave 3+`부터 복합 장갑 코어(`0.78x` 감속 및 1타 넉백 `+310 UU` 확대)와 포물선/바운스 패턴이 순차 등장하도록 재설계
  - **생존력 강화 및 연속 피격 방지(Mercy I-Frames)**: 기본/최대 체력을 `5 -> 8 HP`로 상향하고, 피격 시 `1.0초`간 보호 무적(`GrantDamageInvincibility`)을 부여하여 실수 한 번에 후속 물체들에 연달아 체력이 깎이는 현상 제거, 약점 불일치 경직 시간을 `0.35~0.45초 -> 0.16~0.20초`로 단축
  - **타격/회피 판정 및 필살기 접근성 상향**: 전방 타격 리치(`285 -> 340 UU`) 및 `PERFECT`/`GREAT` 판정 폭 확대, 회피 무적 시간(`0.36 -> 0.48초`) 증가 및 쿨다운(`0.62 -> 0.40초`) 단축, 피버 충전량 상향·지속 시간(`7.0 -> 8.5초`) 연장 및 충격파 필살기(`Q`/`L`) 피버 소모량 완화(`50% -> 40%`)

## [2026-11-04]

### Fixed
- **2D 무대 바닥 타일 깜빡임(플리커링/정렬 역전/스트로브) 현상 근본 해결 (`PhysicStageScenery.*`, `PhysicSpriteFactory.*`, `PhysicPlayerController.cpp`, `PhysicPlayerCharacter.cpp`, `FlyingObjectBase.cpp`, `PhysicFragmentActor.cpp`, `Config/DefaultEngine.ini`)**:
  - **반투명 깊이 정렬(Translucency Sort) 역전 수정**: 기본 3D 유클리드 거리 정렬(`r.TranslucencySortPolicy=0`)에서 바닥 타일과 배경 빌딩이 서로 다른 속도로 횡스크롤될 때 카메라 중심 거리 역전으로 인해 그리기 순서가 매초 뒤집히던 문제를 해결하기 위해 `r.TranslucencySortPolicy=2`(`SortAlongAxis`, `-Y` 축 기준)로 전환하고 모든 `UPaperSpriteComponent` / `UPaperFlipbookComponent`에 명시적 `SetTranslucentSortPriority(-100 ~ +80)` 계층을 부여
  - **배경 빌딩 바닥 침범 제거 및 고정 하부 지반(`FloorFoundationComp`) / 상단 접촉 레일(`FloorTopEdgeComp`) 추가**: 원경 빌딩 하단이 바닥(`World Z = 0`) 아래로 내려오지 않도록 Z 좌표를 정렬하고, 스크롤 타일 뒤편에 불투명 고정 지반 백드롭(`SortPriority = -60`)과 최상단 연속 네온 스틸 접촉선(`SortPriority = -45`)을 배치하여 타일 경계 틈새 및 수평선 떨림을 완전히 차단
  - **고해상도(`128x64`) 비-스트로브 트랙 바닥 타일(`GetFloorTileSprite`) 및 텍스처 클램핑(`TA_Clamp`) 적용**: 고속 스크롤 시 착시 깜빡임을 유발하던 `32x32` 고대비 체커보드 타일을 수평 연속 레이어 기반 `128x64` 트랙 데크 타일로 교체하고, `TA_Wrap`으로 인해 쿼드 상하단 경계에서 반대편 텍셀이 샘플링되던 현상을 `TA_Clamp`로 해결하며, 2D 직교 카메라의 TAA 서브픽셀 지터링(`r.AntiAliasingMethod=0`)을 비활성화

## [2026-10-31]

### Fixed
- **UE 5.8 쿠킹 시 `GameFeatureData` 에셋 매니저 규칙 누락 오류 해결 및 Win64 독립 배포 패키지(`Dist/Windows/Physic.exe`) 생성 완료 (`Config/DefaultGame.ini`, `PackageWin64Release.bat`)**:
  - `Config/DefaultGame.ini`의 `[/Script/Engine.AssetManagerSettings]` 섹션에 `GameFeatureData` (`PrimaryAssetTypesToScan`) 스캔 규칙을 추가하여 UE 5.8 `GameFeatures` 플러그인 쿠킹 검증 오류(`ExitCode=25`) 해결
  - `PackageWin64Release.bat`의 배치 `echo` 구문 내 이스케이프되지 않은 `&` 문자를 수정하고, 전체 C++ 타겟(`Physic`, `PhysicEditor`, `UnrealPak`, `ShaderCompileWorker`, `BootstrapPackagedGame`) 빌드·쿠킹·IoStore/Pak 압축·스테이징·아카이빙을 완료하여 `Dist/Windows/Physic.exe` 독립 실행 패키지 생성 완료

## [2026-10-29]

### Added
- **Win64 독립 실행 파일(`Physic.exe`) 배포 패키징 스크립트 및 런타임 쿠킹 설정 추가 (`PackageWin64Release.bat`, `Config/DefaultGame.ini`, `Config/DefaultEngine.ini`, `PhysicSpriteFactory.cpp`)**:
  - 언리얼 에디터가 없는 PC에서도 단독 실행 가능한 Windows 배포 패키지(`Dist/Windows/Physic.exe`)를 원클릭으로 생성하는 `PackageWin64Release.bat` (`RunUAT.bat BuildCookRun`) 추가
  - 패키징된 빌드(`!WITH_EDITOR`)에서도 런타임 프로시저럴 `UPaperSprite`의 `BakedSourceTexture`, `DefaultMaterial`, `BakedSourceDimension`, `PixelsPerUnrealUnit` 프로퍼티가 정상 바인딩되도록 리플렉션 초기화 보강
  - `Config/DefaultGame.ini` 및 `Config/DefaultEngine.ini`에 기본 엔트리 맵(`/Engine/Maps/Entry`) 및 `/Paper2D` 머티리얼 강제 쿠킹(`DirectoriesToAlwaysCook`) 설정 추가

## [2026-10-21]

### Changed
- **2D 직교 카메라 좌->우 방향 수정 및 웨이브 전진 이동 구현 (`PhysicPlayerController.*`, `PhysicStageScenery.cpp`, `PhysicPlayerCharacter.cpp`, `FlyingObjectBase.cpp`, `PhysicFragmentActor.cpp`)**:
  - 언리얼 좌수 좌표계(Left-Handed)에서 기존 `Y = -1100, Yaw = +90` 카메라가 `-X`(플레이어)를 화면 오른쪽, `+X`(스포너)를 화면 왼쪽에 투영하던 좌우 반전 문제를 해결하기 위해 카메라를 `Y = +1100, Yaw = -90`으로 재배치하고 배경·타일·조준점·이펙트·파편·플로팅 텍스트의 Y 깊이 정렬을 전면 재조정
  - 캐릭터가 화면 왼쪽(`X = -560`)에서 출발해 우측(`+X`)을 바라보며 웨이브 진행도에 따라 실제로 왼쪽에서 오른쪽(`-560 -> -160`)으로 전진하고, 전방 3단 타격 조준점(`LaneTargetReticles`)이 캐릭터 전방(`PlayerX + 115`)을 실시간 추적하도록 개선

### Added
- **Phase 8 웨이브 돌파 GAS 패시브 특성(Perk) 각성 시스템 및 보스 웨이브(Boss Wave) 공세 패턴 (`PhysicGameState.*`, `PhysicPlayerCharacter.cpp`, `ObjectWaveSpawner.cpp`, `PhysicHUDWidget.cpp`, `docs/GDD.md`)**:
  - **웨이브 돌파 3종 무술 특성(Perk) 순환 각성 (`HandleWaveAdvanced`)**:
    - **달인의 안목 (Master's Eye)**: 전방 타격 사거리 및 `PERFECT!` / `GREAT!` 스윗스팟 판정 구간 `+12%` 누적 확장
    - **기공 공명 (Ki Resonance)**: 타격 및 연쇄 격파 시 피버 게이지 충전 속도 `+20%` 누적 증가
    - **금강불괴 (Iron Body)**: 볼링 연쇄 폭파 점수 배율 `+25%` 누적 강화 및 체력 `+1 HP` 즉시 회복
  - **3웨이브 주기 보스 웨이브(`IsBossWave`: Wave 3, 6, 9...) 집중 공세**: 고배점 `BossArmored` 중장갑 코어와 4연속 도미노 대열이 연속 출격하는 전용 보스 웨이브 패턴 및 HUD `[🚨 BOSS WAVE]` / `PERK Lv.X` 실시간 표시 추가

## [2026-10-19]

### Changed
- **캐릭터 외형을 다관절 인체 비율 무도가(128x128 셀쉐이딩 & 4프레임 애니메이션)로 전면 개편 (`PhysicSpriteFactory.cpp`)**:
  - 기존 단순 직사각형(`FillRect`) 블록 조합에서 **2-Pass 다관절 인체 캡슐/폴리곤 렌더러(`DrawArticulatedChain`, `DrawSingleCapsule`, `DrawTriangleFilled`)** 로 교체하고 텍스처 해상도를 `64x64`에서 `128x128`로 4배 향상
  - **세부 인체 부위 구현**: 입체적인 두상·턱선·귀·눈(흰자위/눈동자/하이라이트)·눈썹·코·입, 뾰족한 무도가 헤어스타일, 바람에 일렁이는 두 가닥 붉은 머리띠 리본, 근육질 목과 V넥 오픈 가슴 근육, 민소매 도복 상의 및 검은 띠(매듭·띠 자락), 삼각근 어깨·이두근·전완근·손목 테이핑·오픈핑거 파이터 글러브, 허벅지·무릎·종아리·발목 붕대·무술화까지 완전한 사람 비율로 렌더링
  - **4프레임 플립북 애니메이션**: 달리기 양다리 교차 및 가드 팔 스윙(4프레임 사이클), 히키테(허리 당김) 정권 찌르기/어퍼컷, 축발 지지 옆차기/돌려차기, 공중 무릎 올리기 점프, 기마/호권 숙이기, 잔상 백스텝 회피, 피격 경직 등 모든 동작을 사람 관절 움직임으로 구현

## [2026-10-18]

### Added
- **실시간 AI 자동 시연 쇼케이스 모드 (`UpdateAutoDemoAI`, `ToggleAutoDemoMode`, `PlayDemoShowcase.bat`, `PhysicPlayerCharacter.*`, `PhysicHUDWidget.cpp`)**:
  - 커맨드라인 `-AutoDemo` 실행(`PlayDemoShowcase.bat`) 또는 인게임 `[Tab]` / `[F1]` 키 토글로 즉시 전환되는 **AI 자율 시연(Auto-Play Demo Showcase) 모드** 구현
  - 전방 비행 오브젝트의 고도(`High`/`Mid`/`Low`), 도달 거리(`SweetSpot`), 약점 속성(`PunchOnly`/`KickOnly`/`AnyAttack`/`BossArmored`/`Hazard`)을 실시간 분석하여 점프(`W`)·숙이기(`S`)·저스트 회피(`Shift`)·주먹(`J`)·발차기(`K`)·2단 보스 장갑 연타(`J`→`K`)·충격파 필살기(`Q`) GAS 어빌리티를 `PERFECT!` 타이밍으로 자율 시연
- **Phase 6 GAS GameplayCue 월드 충격파 VFX, 영구 커리어 세이브(`UPhysicSaveGame`), 보스 2단 격파 체력 회복 및 무대 테마 진화 (`PhysicSaveGame.*`, `PhysicFragmentActor.*`, `FragmentPoolSubsystem.*`, `PhysicAbilitySystemComponent.*`, `FlyingObjectBase.*`, `PhysicGameState.*`, `PhysicStageScenery.cpp`)**:
  - **GAS GameplayCue & 오브젝트 풀링 2D 확산 충격파 링 (`GameplayCue.Physic.*`, `APhysicImpactRingActor`)**: 타격 적중(`HitImpact`), 볼링 연쇄 폭발(`ChainExplosion`), 장갑 파쇄(`ArmorCrack`), 충격파 필살기(`ShockwaveUlt`) 시 GAS `ExecuteGameplayCue`와 연동하여 피격 지점에 2D 확산 링과 플로팅 월드 텍스트(`PERFECT!`, `2 CHAIN!`, `ARMOR CRACK!`, `BOSS SMASH! +1 HP`)를 오브젝트 풀링 방식으로 생성
  - **2단 복합 장갑 보스 격파 체력 회복 (`RestorePlayerHealth`)**: `BossArmored` 타겟을 1타 주먹(`J`) 장갑 파쇄 후 2타 발차기(`K`)로 반사 사출 성공 시 GAS Instant GameplayEffect를 통해 체력 `+1 HP` 회복 보너스 부여
  - **영구 커리어 세이브 시스템 (`UPhysicSaveGame`)**: 최고 점수(`BestScore`), 최대 콤보(`BestCombo`), 최장 볼링 연쇄(`BestBowlingChain`), 누적 격파 수(`TotalObjectsSmashed`)를 `Saved/SaveGames/PhysicSmasherCareer.sav` 슬롯에 자동 저장 및 복원하고 HUD/게임오버 모달에 표시
  - **웨이브 단계별 무대 네온 테마 진화 (`APhysicStageScenery`)**: 웨이브 진행(Wave 1~4+) 및 피버 타임 돌입에 따라 패럴랙스 빌딩 스카이라인 색상이 다이나믹하게 변화
- **Phase 5 심화 액션 기믹, GAS 필살기 어빌리티 및 프로시저럴 아케이드 사운드 확장 (`PhysicAudioSynth.*`, `PhysicGameplayAbilities.*`, `FlyingObjectBase.*`, `PhysicPlayerCharacter.*`, `ObjectWaveSpawner.cpp`, `docs/GDD.md`)**:
  - **GAS 충격파 필살기 어빌리티 (`UGA_PhysicShockwaveUlt` / `Ability.Action.Ultimate`)**: `[Q]` / `[L]` / `[마우스 휠클릭]` 입력 시 피버 게이지 50%를 소모(피버 모드 중 무료)하여 화면 내 모든 활성 오브젝트를 일제히 반사 사출 및 파편 폭파시키는 광역 어빌리티 추가
  - **자세 연계 입체 물리 탄도 (Stance-Combo Trajectories)**:
    - `숙이기(S) + 발차기(K)`: 하단 오브젝트를 우측 상단 대각선(`VZ = +440`)으로 띄워 보내 중·상단 레인의 뒤쪽 물체들까지 대각선으로 관통 폭파하는 **대각선 어퍼킥** 구현
    - `점프(W) + 발차기(K)`: 상단 오브젝트를 바닥으로 강하게 내리꽂아(`VZ = -640`) 지면 바운스 후 전 레인을 휩쓰는 **공중 급강하 바운스킥** 구현
    - `숙이기(S) + 주먹(J)`: 파편들이 상향 대각선으로 솟구치는 **어퍼컷 파편 분쇄** 구현
  - **2단 복합 장갑 보스 타겟 (`EObjectWeakness::BossArmored`)**: 1타 **주먹(`J`)** 으로 붉은/황금 외피 장갑을 파쇄(장갑 파편 비산 + `+235 UU` 넉백 후 푸른 코어 노출)하고, 이어서 2타 **발차기(`K`)** 로 노출된 코어를 특대형 볼링 투사체로 사출하는 2단계 격파 오브젝트 및 웨이브 패턴 추가
  - **프로시저럴 16-bit PCM 아케이드 사운드 합성기 (`UPhysicAudioSynth`)**: 외부 오디오 에셋 없이 `USoundWaveProcedural`을 통해 헛스윙, 주먹 파편 격파, 발차기 반사, 연쇄 폭발(Chain 횟수에 비례해 피치 반음씩 상승), 장갑 파쇄, 필살기 충격파, 점프, 회피, 가드 경직, 피격, 피버 팡파르 등 11종의 효과음을 실시간 합성 및 재생

### Changed
- **언리얼 게임플레이 어빌리티 시스템(GAS) 전면 도입 및 기획서 반영 (`docs/GDD.md`, `Physic.uproject`, `Physic.Build.cs`, `PhysicGameplayTags.*`, `PhysicAttributeSet.*`, `PhysicAbilitySystemComponent.*`, `PhysicGameplayAbilities.*`)**:
  - 기획서(`docs/GDD.md`)에 GAS 아키텍처(`UPhysicAbilitySystemComponent`, `UPhysicAttributeSet`, Native Gameplay Tags, `UGameplayAbility` 5종, `UGameplayEffect` 4종) 명세 추가
  - `APhysicPlayerCharacter`에 `IAbilitySystemInterface`를 구현하고 모든 입력(주먹, 발차기, 점프, 숙이기, 회피)을 `TryActivateAbilityByTagName`을 통한 GAS 어빌리티(`UGA_PhysicPunch`, `UGA_PhysicKick`, `UGA_PhysicJump`, `UGA_PhysicCrouch`, `UGA_PhysicDodge`) 발동으로 전환
  - 가드 경직(`State.Debuff.Stunned`) 태그 활성 시 모든 어빌리티의 `ActivationBlockedTags`가 작동하여 행동을 자동 차단하고, 회피 쿨다운(`Cooldown.Movement.Dodge`), 무적(`State.Dodging.Invincible`), 피버(`State.Buff.Fever`) 태그 및 `Health`/`FeverGauge` 어트리뷰트를 `UGameplayEffect`로 동기화
  - HUD 좌측 상단에 현재 활성화된 GAS GameplayTag 목록(`GAS TAGS`)을 실시간 표시
- **캐릭터 가시성 확대 및 상·중·하 3단 타격 조준점(Reticle) 직관화 (`PhysicTypes.h`, `PhysicSpriteFactory.cpp`, `PhysicPlayerCharacter.cpp`, `PhysicStageScenery.cpp`, `PhysicPlayerController.h`)**:
  - 캐릭터 스프라이트 크기를 `128x128`에서 `230x230 UU`로 대폭 확대하고 2D 직교 카메라 폭(`BaseOrthoWidth`)을 `1920`에서 `1460`으로 줌인하여 화면 내 캐릭터와 상·중·하 고도 비율을 명확히 개선
  - 상(`High=290`)·중(`Mid=175`)·하(`Low=65`) 고도를 캐릭터의 실제 신체 부위(서 있을 때 다리=하단, 가슴/주먹=중단, 머리 위/점프=상단)와 1:1 매칭
  - 캐릭터 전방에 떠 있던 단일 거대 타원을 제거하고, 상·중·하 각 레인 높이에 개별 조준점(`LaneTargetReticles`)을 배치하여 현재 캐릭터 자세가 겨냥하는 고도의 조준점 하나만 밝게 점등되도록 개선

### Added
- **Phase 1 ~ Phase 4 전체 게임플레이 C++ 구현 및 빌드 검증 완료 (`Physic Smasher`)**:
  - **프로젝트 및 설정 구성 (`Physic.uproject`, `Config/*.ini`, `Source/Physic/*`)**:
    - Unreal Engine 5.8 (`Paper2D`, `EnhancedInput`, `UMG`, `Slate`) 모듈 및 입력 매핑(`JumpAction`, `CrouchAction`, `DodgeAction`, `PunchAction`, `KickAction`) 구성
    - VS Code 원클릭 빌드/디버깅 설정(`.vscode/tasks.json`, `.vscode/launch.json`) 및 배치 스크립트(`GenerateVSCodeProject.bat`, `BuildEditor.bat`, `PlayStandaloneGame.bat`) 추가
  - **프로시저럴 Paper2D 픽셀아트 팩토리 (`UPhysicSpriteFactory`)**:
    - 무도가 캐릭터 자세별(Standing, Jumping, Crouching, Dodging, Stunned) 및 공격별(Punch, Kick) 애니메이션 플립북(`UPaperFlipbook`) 런타임 생성
    - 약점 속성별 오브젝트(붉은 오라 나무 상자, 푸른 오라 철제 드럼통, 황금 스타 코어, 보라 가시 철퇴), 오라 링, 타격 슬래시, 파편(`Variant 0~3`), 배경/바닥 타일 `UPaperSprite` 생성 및 캐싱
  - **플레이어 3단 고도 & 자세·타격 액션 (`APhysicPlayerCharacter`, `APhysicPlayerController`)**:
    - 점프(상단 타격/하단 회피), 숙이기(하단 타격/상·중단 회피), 백스텝 회피(무적 I-Frame 및 `JUST DODGE!` 판정) 구현
    - 주먹(`J`/좌클릭) 및 발차기(`K`/우클릭) 거리 기반 `PERFECT` / `GREAT` / `GOOD` 타이밍 판정, 역경직(Hit Stop), 2D 직교 카메라 트라우마 쉐이크 및 줌 펀치(Zoom Punch) 구현
  - **비행 오브젝트 & 2D 물리 파편화/볼링 반사 연쇄 격파 (`AFlyingObjectBase`, `APhysicFragmentActor`, `UFragmentPoolSubsystem`)**:
    - 직선(`Linear`), 포물선(`Parabolic`), 바닥 바운스(`Bouncing`) 3종 비행 궤적 구현
    - `[PunchOnly]` 주먹 적중 시 `UFragmentPoolSubsystem`을 통해 다수의 2D 물리 파편 사출 및 지면 바운스 연출
    - `[KickOnly]` 발차기 적중 시 우측(`+X`) 고속 반사 사출 및 후속 오브젝트 도미노 연쇄 폭발(`ShatterFromChainHit`,危險 장애물 포함 분쇄) 구현
    - 약점 불일치(Mismatch) 시 가드/손 저림 경직(`0.42s`) 및 콤보 리셋 페널티 구현
  - **웨이브 스포너, 스크롤 무대 및 UMG HUD (`AObjectWaveSpawner`, `APhysicStageScenery`, `APhysicGameMode`, `APhysicGameState`, `UPhysicHUDWidget`)**:
    - `UDataTable` 연동 및 6종의 프로시저럴 리듬/도미노 웨이브 패턴 무한 생성기 구현
    - 우→좌 무한 스크롤 바닥 타일, 패럴랙스 빌딩 스카이라인, 상·중·하 레인 가이드 라인 및 타격 판정 존(Hit Zone) 호흡 링 구현
    - 체력(HP), 자세(Stance), 웨이브/배속, 스코어/최고점수, 콤보, 최장 볼링 연쇄 기록, 피버 게이지 바 및 게임오버/즉시 재시작(`[R]`/`[Enter]`) UMG HUD 구현
- **기획서 작성 (`docs/GDD.md`)**: 언리얼 엔진 5 (Paper2D + C++ & Blueprint) 기반 2D 횡스크롤 물리 격파 액션 게임 기획서 초안 작성
  - 상·중·하 3단 고도 라인 및 점프/숙이기/회피 조작 체계 정의
  - 주먹(파편화 파괴) vs 발차기(물리 반사 사출 및 뒤쪽 물건 연쇄 격파) 약점 매칭 시스템 설계
  - 핵심 C++ 클래스(`APhysicPlayerCharacter`, `AFlyingObjectBase`, `UFragmentPoolSubsystem`, `AObjectWaveSpawner`) 아키텍처 및 MVP 4단계 로드맵 수립
- **프로젝트 자율 실행 환경 및 Git 초기화 (`GEMINI.md`, `.gitignore`, `.gitattributes`, `README.md`, `.vscode/settings.json`)**:
  - `main` 브랜치 기반 로컬 Git 저장소 초기화 및 작업 단위별 자동 커밋 체계 구성
  - 언리얼 엔진 5 C++/에셋용 `.gitignore`, `.gitattributes` 및 프로젝트 개요 `README.md` 추가
  - VS Code(`geminicodeassist.agentYoloMode: true`) 및 Antigravity(`CASCADE_COMMANDS_AUTO_EXECUTION_EAGER`, `ARTIFACT_REVIEW_MODE_TURBO`) YOLO 자동 승인 설정 적용
