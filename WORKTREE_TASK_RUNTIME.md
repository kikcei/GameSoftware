# 작업 1 — 실행·저장 안정성과 프레임 성능

## 목표

전투 이벤트가 몰려도 저장과 모델 초기화가 플레이 프레임을 길게 점유하지 않도록 한다.
최신 보스 애니메이션을 포함한 기준 커밋 65ec14ea4afadbe4d678391e06b9ee596fd688e4에서 시작한다.
현재 브랜치는 codex/runtime-stability다.

## 묶인 문제와 근거

1. 전투 적중, 피격, 드랍 습득이 dirty 상태를 만들면 Prototype.UpdateGameplay가 즉시 전체 Save를 호출한다.
   LegacyState.Save는 주민, 외형과 전투를 직렬화하고 flush 및 파일 교체를 게임 스레드에서 수행한다.
   보상 보존은 작업 2가 담당하고, 저장 호출과 디스크 쓰기 빈도는 이 작업에서 해결한다.
2. ModelRenderer.Queue의 첫 Resolve에서 GLB 읽기, 보스 클립 생성과 GPU 메시 업로드까지 이어진다.
   첫 보스 등장 및 새 모델 진입 때 프레임 지연이 생길 수 있다. 현재 지연 시간은 미측정이다.
3. 생성형 보스 애니메이션의 초기 생성 비용과 실제 동작 품질은 검증이 남아 있다.
   초기화와 캐시 경로를 점검하고, 화면에서 판단할 항목은 사용자 확인 목록으로 남긴다.

## 소유 파일

| 파일 | 수정 역할 |
| --- | --- |
| [Prototype.h](C:/Users/kikce/.codex/worktrees/runtime-stability/GameSoftware/SimpleGame/Prototype.h) | dirty 소비, 저장 예약, 저장 완료·실패 처리와 공통 UI 연결 |
| [LegacyState.h](C:/Users/kikce/.codex/worktrees/runtime-stability/GameSoftware/SimpleGame/LegacyState.h) | 스냅샷 직렬화, 저장 재시도, 백업과 원자적 파일 교체 |
| [SimpleGame.cpp](C:/Users/kikce/.codex/worktrees/runtime-stability/GameSoftware/SimpleGame/SimpleGame.cpp) | 초기 로딩, 종료 직전 저장 완료 및 게임 루프 연결 |
| [ModelRepository.cpp](C:/Users/kikce/.codex/worktrees/runtime-stability/GameSoftware/SimpleGame/ModelRepository.cpp) | GLB·클립 준비와 CPU 캐시 |
| [ModelRepository.h](C:/Users/kikce/.codex/worktrees/runtime-stability/GameSoftware/SimpleGame/ModelRepository.h) | 필요한 준비 API |
| [ModelRenderer.cpp](C:/Users/kikce/.codex/worktrees/runtime-stability/GameSoftware/SimpleGame/ModelRenderer.cpp) | GL 스레드의 업로드와 캐시, 프레임 작업량 제어 |
| [ModelRenderer.h](C:/Users/kikce/.codex/worktrees/runtime-stability/GameSoftware/SimpleGame/ModelRenderer.h) | 준비 상태와 렌더러 연결 |
| [ModelAnimation.cpp](C:/Users/kikce/.codex/worktrees/runtime-stability/GameSoftware/SimpleGame/ModelAnimation.cpp) | 재생·전환·시각 동기화 |
| [ModelAnimation.h](C:/Users/kikce/.codex/worktrees/runtime-stability/GameSoftware/SimpleGame/ModelAnimation.h) | 애니메이션 인터페이스 |
| [BossAnimations.cpp](C:/Users/kikce/.codex/worktrees/runtime-stability/GameSoftware/SimpleGame/BossAnimations.cpp) | 최초 생성 비용과 생성 클립의 안정성 |
| [SimpleGame.vcxproj](C:/Users/kikce/.codex/worktrees/runtime-stability/GameSoftware/SimpleGame/SimpleGame.vcxproj) | 추가 소스와 공통 프로젝트 등록 |
| [SimpleGame.vcxproj.filters](C:/Users/kikce/.codex/worktrees/runtime-stability/GameSoftware/SimpleGame/SimpleGame.vcxproj.filters) | 공통 프로젝트 필터 등록 |
| [모델 로더 안내](C:/Users/kikce/.codex/worktrees/runtime-stability/GameSoftware/모델_로더_사용_안내.txt) | 로딩·애니메이션 변경 설명 |
| [프로토타입 실행 안내](C:/Users/kikce/.codex/worktrees/runtime-stability/GameSoftware/프로토타입_실행_안내.txt) | 저장과 초기화 안내 |

필요한 저장·로딩 전용 소스 파일을 추가할 수 있다.
LevelOneCombat.h, LevelOneMap.h, BossAttackTiming.h는 인터페이스를 참조한다.

## 구현 순서

1. 저장 요청을 모아 처리한다. 연속 적중마다 전체 파일을 다시 쓰는 호출을 제거한다.
   명시 저장·종료 시에는 마지막 진행이 저장되도록 하고, 실패한 요청은 완료될 때까지 유지한다.
2. 직렬화와 디스크 쓰기를 분리할 경우 게임 스레드에서 불변 스냅샷을 캡처한다.
   작업 스레드는 살아 있는 전투·주민 객체를 직접 읽지 않으며, 오래된 스냅샷이 최신 것을 덮어쓰지 않게 한다.
   종료, 재시도, 임시 파일 교체와 이전 버전 백업까지 한 저장 경로에서 처리한다.
3. 보스와 시작 지역의 모델 준비를 플레이 진입 전 로딩 단계에 배치한다.
   추가 모델은 필요 시 준비하며 OpenGL 생성·업로드는 컨텍스트 소유 스레드에서 수행한다.
   현재 규모에 맞는 최소 구조를 사용하고, 실제 필요성이 확인된 경우 업로드 예산을 둔다.
4. 기존 RenderDiagnostics에 저장 소요 시간과 모델 최초 준비 시간 등 분석 항목을 연결한다.
   콘솔은 기존의 간단한 FPS·draw call·위치 출력을 유지한다.
5. 작업 2에서 전달한 UI·좌표·프로젝트·저장 버전 연결을 통합 단계에 적용한다.

## 통합 계약

- LevelOneCombat의 Update, TakeDirty, Write, Read 호출 계약을 유지한다.
- 작업 2의 저장 블록이 확장되면 LegacyState 바깥 버전과 변환 전 백업을 함께 검토한다.
- 작업 2가 새 소스를 추가하면 전달받은 파일을 프로젝트에 등록한다.
- 필요하면 INTEGRATION_NOTES_RUNTIME.md에 변경 API와 통합 요구를 기록한다.
- 작업서와 공통 AGENTS.md는 두 브랜치의 전체 작업 범위를 나타낸다.

## 완료 판단과 검토

- 저장 요청 폭주가 한정된 저장 작업으로 합쳐지고, 실패·종료 시 마지막 요청이 남지 않는다.
- 기존 저장을 읽고 변환 전 원본을 보존하는 경로가 유지된다.
- GLB 및 보스 클립을 매 프레임 재생성하지 않으며 같은 메시의 GPU 캐시를 재사용한다.
- 소유 파일과 저장 수명·스레드 접근을 정적 검토하고 git diff --check를 통과한다.
- 사용자 확인 항목은 연속 전투 중 프레임 시간, 최초 보스 등장, 즉시 종료·재시작, 저장 실패 후 복구다.

## 현재 상태

워크트리와 작업 범위를 구성했다. 문제 해결 코드는 이후 이 워크트리에서 구현한다.
