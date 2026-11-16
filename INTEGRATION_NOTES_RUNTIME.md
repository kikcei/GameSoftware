# 런타임 작업 및 통합 결과

두 워크트리의 최종 통합 결과는 dev 브랜치에 반영했다. 런타임 작업 원본은 codex/runtime-stability에 보존한다.
combat-continuity의 LevelOneCombat.h, LevelOneMap.h, HuntingJourney.h 및 관련 기획 안내를 받아
이 워크트리의 Prototype.h, LegacyState.h와 프로젝트 진입점에 연결한다.

## 저장 수명

- LegacyState.Save의 true는 스냅샷 요청 접수를 뜻한다. PollSave는 실제 기록 완료·실패를 갱신한다.
- 게임 스레드가 전투·마을·외형·원정 상태를 문자열로 캡처한다. SaveWriter는 이 문자열만 읽는다.
- 작업자는 한 개이며 최신 대기 스냅샷을 유지한다. 기록 순서를 뒤집지 않고 실패는 2초 뒤 재시도한다.
- 게임 종료는 최종 Save 후 FlushSave로 합류한다. 디스크 쓰기가 계속 실패하면 종료 오류를 출력한다.
  쓰기가 성공한 임시 파일은 원자적 이름 교체에 사용하며 교체 실패 시 복구를 위해 남는다.
- 새 형식은 LEGACY_V8 / LEVEL_ONE_V4 / HUNTING_JOURNEY_V1이다.
  V1~V7의 이전 저장은 원본을 .pre-v8.bak으로 보관한 후 교체한다.
- 기존 저장을 불러와도 실제 새 저장은 사용자가 게임을 실행할 때 수행된다.

## 진입점

- OpenSave 후 등록 모델과 주민 외형을 ModelRenderer.Warmup으로 준비한다.
- Prototype.RefreshCombatRegion은 지역 선택과 지형 캐시를 갱신한다.
- SceneGraph 순회 중에는 장면 변경을 예약하고 SyncScene에서 Actor를 교체한다.
- 전투와 미니맵은 지역 좌표, 화면은 청크 상대 좌표, 모니터링은 월드 좌표를 사용한다.
- 원정 미회수 보상은 활성 사냥터에서 배치하고, 첫 지역의 상태와 영구 처치 기록을 보존한다.

## 사용자 검증

첫 실행의 준비 시간과 플레이 중 첫 보스 등장, 연속 적중 시 프레임 시간,
저장 대기·완료 표시, 즉시 종료 후 재실행, 쓰기 실패 후 복구,
드랍 한도와 물약 잔량, 보스 구역 출입, 세 패턴, 남북 원정 이동을 확인한다.
정적 검토와 프로젝트 항목·diff 검사를 수행한다. 빌드·실행·성능 실측은 사용자 담당이다.
