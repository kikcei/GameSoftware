# 워크트리 작업 지침

현재 브랜치를 확인한다. dev에서는 통합본 전체를 관리하고 워크트리 브랜치에서는 다음 작업서의 담당 범위를 따른다.

| 브랜치 | 작업서 |
| --- | --- |
| dev | INTEGRATION_NOTES_RUNTIME.md |
| release | INTEGRATION_NOTES_RUNTIME.md (검증한 dev의 패스트포워드 수용 전용) |
| codex/runtime-stability | WORKTREE_TASK_RUNTIME.md |
| codex/combat-continuity | WORKTREE_TASK_COMBAT.md |

공통 기준 커밋은 65ec14ea4afadbe4d678391e06b9ee596fd688e4다. 기존 보스 애니메이션 변경을 포함한다.

- 일반 개발과 한글 제목·본문 커밋은 dev에서 수행한다. release에 직접 작업·커밋하지 않는다.
- 빌드·테스트·게임 실행은 사용자가 담당한다. 코드 정적 검토를 마치고 사용자가 실행 확인에서 이상이 없다고 알린 변경만 release에 반영한다.
- release 반영은 깨끗한 작업 트리에서 `git switch release`, `git merge --ff-only dev`, `git switch dev` 순서로 수행한다. 병합 커밋을 만들지 않는다.
- release가 dev의 조상이 아니면 병합을 중단하고 분기 원인을 확인한다. 패스트포워드를 만들기 위해 기존 공개 이력을 임의로 재작성하거나 reset/강제 푸시하지 않는다.
- 이 저장소의 로컬 설정은 `merge.ff=only`, `pull.ff=only`, `branch.release.mergeOptions=--ff-only`로 유지한다. 새 클론에서는 `git config --local merge.ff only`, `git config --local pull.ff only`, `git config --local branch.release.mergeOptions --ff-only`로 적용한다. 로컬 Git 설정은 클론에 자동 전달되지 않는다.
- 푸시는 사용자가 명시적으로 요청한 경우에만 수행한다.
- 워크트리 브랜치에서는 작업서에 지정된 소유 파일에서 수정한다. dev에서는 두 작업의 통합 코드와 인터페이스를 함께 관리한다.
- 소유 범위를 넘어서는 변경은 작업별 통합 메모에 함수명, 필요한 호출과 저장 형식을 구체적으로 기록한다.
- 공통 파일 연결은 런타임 작업 담당자가 통합 단계에서 적용한다.
- 빌드, 테스트 실행, 게임 실행과 화면·성능 결과 확인은 사용자가 담당한다. 사용자의 명시적인 실행 요청이 있으면 해당 요청을 따른다.
- 코드와 데이터 정적 검토, 프로젝트 항목 확인, git diff --check를 수행한다.
- C++14와 저장소 .clang-format의 Allman 스타일을 따른다.
- 저장 호환성, 기존 진행도와 보상 총량을 보존한다. 사망 후 전승 NPC 생성은 삭제된 기획을 따른다.
- 실제 측정 없이 FPS 개선 수치를 단정하지 않는다.
- 각 작업의 진행 결과, 남은 조건과 사용자 확인 항목을 자기 작업서에 기록한다.
