# Changelog

프로젝트의 주요 변경 사항을 기록합니다.

## [2026-10-18]

### Added
- **기획서 작성 (`docs/GDD.md`)**: 언리얼 엔진 5 (Paper2D + C++ & Blueprint) 기반 2D 횡스크롤 물리 격파 액션 게임 기획서 초안 작성
  - 상·중·하 3단 고도 라인 및 점프/숙이기/회피 조작 체계 정의
  - 주먹(파편화 파괴) vs 발차기(물리 반사 사출 및 뒤쪽 물건 연쇄 격파) 약점 매칭 시스템 설계
  - 핵심 C++ 클래스(`APhysicPlayerCharacter`, `AFlyingObjectBase`, `UFragmentPoolSubsystem`, `AObjectWaveSpawner`) 아키텍처 및 MVP 4단계 로드맵 수립
- **프로젝트 자율 실행 환경 및 Git 초기화 (`GEMINI.md`, `.gitignore`, `.gitattributes`, `README.md`, `.vscode/settings.json`)**:
  - `main` 브랜치 기반 로컬 Git 저장소 초기화 및 작업 단위별 자동 커밋 체계 구성
  - 언리얼 엔진 5 C++/에셋용 `.gitignore`, `.gitattributes` 및 프로젝트 개요 `README.md` 추가
  - VS Code(`geminicodeassist.agentYoloMode: true`) 및 Antigravity(`CASCADE_COMMANDS_AUTO_EXECUTION_EAGER`, `ARTIFACT_REVIEW_MODE_TURBO`) YOLO 자동 승인 설정 적용

