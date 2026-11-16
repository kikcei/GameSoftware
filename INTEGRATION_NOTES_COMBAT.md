# 전투 작업 통합 계약

## 저장

LevelOneCombat.h, LevelOneMap.h, HuntingJourney.h를 런타임 워크트리에 반영한다.
LevelOneCombat.Write는 LEVEL_ONE_V4의 헤더에 명성, wilderness와 소수 경험치 잔여량을 기록한다.
V1~V3 읽기는 유지하며 드랍 가치는 double로 보존한다.

LegacyState에 HuntingJourney journey를 추가하고 combat 바로 뒤에 읽고 쓴다.
바깥 저장은 LEGACY_V8이며 이전 저장을 .pre-v8.bak으로 보관한다.
HUNTING_JOURNEY_V1은 세계 시드, 활성 지역의 정수 좌표, 원정 완료 횟수,
미회수 보상과 첫 지역 아카이브를 보관한다. 아카이브는 최대 256KiB다.
이전 버전은 journey.Initialize(combat.seed)로 복원한다.
활성 combat.seed는 journey.RegionSeed(journey.ActiveRegion())와 같아야 한다.

## 게임 루프와 좌표

- journey.Select(combat,chunkX,chunkY)가 true이면 farmingMap.Generate(combat.seed,journey.Away())로 갱신한다.
- map.CombatArea(x,y)는 지역 좌표에서 사냥 가능 여부를 반환한다.
- combat.Update에는 journey.LocalX(chunkX,localX), LocalY(chunkY,localY)를 전달한다.
- Update 후 journey.CollectProgress(combat,map,x,y)를 호출한다.
  combat.TakeDirty와 journey.TakeDirty는 각각 소비해 저장 요청으로 합친다.
- 렌더링 상대 좌표는 enemy.x + (regionX*5-chunkX)*16이다. drop과 projectile도 같다.
  미니맵·보스 판정은 지역 좌표, 모니터링 JSON은 OriginX/Y를 더한 월드 좌표를 사용한다.
- 지역 변경 시 Actor 교체는 SceneGraph 순회가 끝난 SyncScene에서 처리한다.
- Terrain(worldTileX,worldTileY)은 정수 타일 좌표로 지형을 반환한다.
  실제 배치와 플레이어 충돌은 같은 지형을 질의한다. 마을 지대는 기존 마을·도로를 유지한다.

## 공격과 표시

Projectile.hazard는 warning>0이면 노란 점선 장판, 이후 붉은 장판으로 표시한다.
radius는 타일 단위다. 추가 예고는 0.55초, 생성부터 수명은 2초다.
공통 공격은 0.9초 발동·0.5초 마무리 계약을 유지한다.
chargeRemaining은 일시 돌진 상태이며 불러오기 때 교전을 초기화한다.
HUD에 combat.renown, journey.Completed()와 현재 원정 좌표를 표시한다.

## 사용자 확인

드랍 한도·물약 잔량, 경계 출입, 몬스터 밀집, 세 패턴과 예고 시각,
남북 원정 전환, 이탈 보상, 기존 저장 변환과 재시작을 확인한다.
