# Physic Smasher (가제)

Unreal Engine 5 (Paper2D + C++ & Blueprint) 기반 **2D 횡스크롤 물리 격파 액션 게임** 프로젝트입니다.

## 핵심 특징
- **3단 고도(상·중·하) & 자세 액션**: 점프(`W`/`Space`), 기본, 숙이기(`S`), 회피(`Shift`)로 날아오는 물체의 고도에 대응하고 위험물을 회피합니다.
- **주먹(Punch) vs 발(Kick) 약점 매칭**:
  - **주먹 (`J` / 좌클릭)**: `[주먹 약점]` 물체를 타격하여 다수의 2D 물리 파편(Fragments)으로 산산조각 냅니다.
  - **발차기 (`K` / 우클릭)**: `[발 약점]` 물체를 강하게 걷어차 우측 뒤로 날려 보내며, 뒤따라오는 물체들을 도미노처럼 **연쇄 격파(Chain Hit)** 합니다.
- **2D 물리 최적화**: XZ 평면 구속(Planar Constraint) 및 `UFragmentPoolSubsystem` 기반 파편 오브젝트 풀링을 적용합니다.

## 문서
- [게임 기획서 (GDD)](./docs/GDD.md)
- [변경 이력 (CHANGELOG)](./CHANGELOG.md)
- [프로젝트 자율 실행 및 개발 규칙 (GEMINI.md)](./GEMINI.md)
