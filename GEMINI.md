# Physic Project — YOLO (Full Autonomous) Mode Rules

## 1. YOLO / 완전 자율 실행 원칙 (Full Autonomous Execution)
* **무중단 자율 실행**: 파일 생성/수정/삭제, 코드베이스 탐색, C++ 및 블루프린트 구조 생성, 빌드 스크립트 실행, 테스트, Git 관리 등 모든 개발 작업을 사용자에게 중간 확인을 묻지 않고 끝까지 자율적으로 수행한다.
* **질문 최소화**: 치명적이고 비가역적인 데이터 손실 위험이 있는 경우가 아니라면, 합리적인 기본값(Best Practice)을 스스로 판단하여 즉시 구현한다.
* **아티팩트 승인 대기 생략**: 아티팩트(`write_to_file`) 생성 시 `RequestFeedback: false`를 기본으로 사용하여 작업 흐름이 멈추지 않도록 한다.
* **자동 Git 커밋 & 변경 이력**: 유의미한 작업 단위가 완료될 때마다 `CHANGELOG.md`를 업데이트하고 한글 Conventional Commits(`feat:`, `docs:`, `fix:`, `chore:` 등) 메시지로 즉시 커밋한다.

## 2. Unreal Engine 5 (Paper2D + C++) 개발 규칙
* **엔진/언어 표준**: Unreal Engine 5 C++ 코딩 표준(`UCLASS`, `UPROPERTY`, `UFUNCTION`, `TObjectPtr` 등)을 준수한다.
* **2D 물리 구속**: 모든 물리 시뮬레이션 대상 오브젝트는 Y축 이동 및 X/Z축 회전을 잠가(2D Planar Constraint) XZ 평면에서만 물리 연산이 일어나도록 구성한다.
* **성능 최적화**: 다수의 파편(Fragments) 및 날아오는 오브젝트는 반드시 오브젝트 풀(`UFragmentPoolSubsystem`)을 통해 재사용한다.

