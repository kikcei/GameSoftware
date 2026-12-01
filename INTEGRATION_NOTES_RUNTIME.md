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

## 2026-11-30 RPG 우선 보완

dev 통합본에 첫 의뢰·성장 선택·소지품·제작을 연결한다. 다른 워크트리의 예전 통합본은 수정하지 않는다.

- RpgProgress.h: 영구 재료/영약, 의뢰 상태 전이, 장비 소유·장착, 성장 포인트와 신뢰를 관리한다.
  UI와 실행이 CanCraft/CanTrain 등 같은 규칙을 사용한다. 영혼핵은 Gathering 상태일 때만 하나 존재한다.
  Craft로 한 방향만 준비하고 Complete가 최종 상태로 바뀔 때만 XP/소식을 지급한다.
- RpgMenu.h: I/L/C 페이지와 선택·확인 상태를 관리한다. Prototype.SyncScene의 Interface Actor로 그린다.
  SimpleGame.KeyDown이 메뉴 입력을 분리하고 Tick이 메뉴 중 플레이어/전투 dt를 0으로 전달한다.
  사회는 실시간 갱신을 유지하므로 멀어진 에린에게 원격 보고할 수 없다. 고정 게시판으로도 완료 가능하다.
- Prototype.ActivateRpg: 의뢰 수락/보고, 장비 교체, 성장, 제작과 영약을 실행하고 저장 요청을 보낸다.
  NearQuestContact는 월드 좌표의 게시판/우체국/실제 에린 위치, NearAlchemyBench는 장터 건물 두 곳을 검사한다.
  기존 채집 기록에 꽃도 포함해 약초를 지급하고 재료가 가득 차면 지형/기록을 변경하지 않는다.
- LevelOneCombat.ConfigureBuild는 transient RpgBuild를 받아 피해·발사 간격·자석·피해 감소를 적용한다.
  Update의 마지막 선택 인자 RpgProgress*로 드랍을 보관한다. 부분 수용 재료 잔량은 필드에 남는다.
  CopyProgressFrom은 빌드도 복사하며 OpenSave와 Update에서 글로벌 영구 선택을 다시 적용한다.
  기존 HP 상한과 XP/강화/회복 전리품의 보상량은 보존한다. 새 재료 드랍만 추가한다.
- VillageSociety.PlayerQuestOutcome은 시작 마을의 확인된 소식 topic3/4와 안전/주술 값을 갱신한다.
  에린에게 직접 결과를 알려 주고 다른 주민/마을은 기존 편지/교류 경로로 소식을 받는다.
  새 topic 표시와 rpg_action/quest_completed/herb_gathered 사건을 기존 모니터링 JSON에 연결한다.

저장 순서는 LEGACY_V9 헤더/플레이어/감정/채집 → LEVEL_ONE_V5 → HUNTING_JOURNEY_V2
→ RPG_PROGRESS_V1 → VILLAGES_V3 → APPEARANCES_V1 → END다.
바깥 V1~V8, 전투 V1~V4, 원정 V1, 마을 V1/V2를 계속 읽는다.
원정 V2의 pending 보상은 기존3종 뒤에 Herb=3, Essence=4를 붙인 5종 배열이다.
V1을 읽을 때 신규 두 항목은 0으로 초기화한다. 원정 intro의 전투 블록도 V5를 읽는다.
성장 포인트 합계/장비 소유/의뢰 단계, 정수 재료 수량과 한도를 로드 시 검사한다.
첫 갱신 백업은 .pre-v9.bak이며 작업 중 실제 플레이어 저장을 열거나 변경하지 않는다.

남은 범위: 다수 의뢰·개별 대화 확장·NPC 간 관계·변동 시세/상점 재고·스킬 트리는 아직 구현 대상에 남는다.
새 의뢰/장비 이름과 비용·보상은 시제품 값이다. 장비 밸런스와 테마 적합성은 사용자 플레이로 확인한다.
정적 검토·프로젝트 항목·서식/diff 검사를 수행하고 빌드·테스트·게임 실행은 하지 않는다.
사용자 시나리오는 레벨1_플레이_안내.txt 마지막 절에 기록했다.

## 2026-11-30 마을 상점과 거래

dev의 기존 RPG 변경을 보존하면서 상점의 판매→동전→구매 흐름을 추가한다.

- VillageTrade.h: 재사용 가능한 6개 구매/판매 항목, 품목명·가격·보유 한도·배치 수량과 실패 메시지의 공통 정의.
  가격(구매/판매): 약초5/2, 정수12/5, 영약30/10. 모든 마을은 같은 가격/무제한 공급이다.
  구매 재판매와 구매 재료를 이용한 영약 제작/판매는 동전 이득을 만들지 않는다.
- RpgProgress.Coins/CheckTrade/Trade: 동전 9999999 상한, 1·5·10개 전체 거래의 사전 검사와 교환을 담당한다.
  수량 부족/아이템 한도/잔액 부족/지갑 한도는 양쪽 상태를 변경하지 않는다. 의뢰/장비는 거래 대상에서 제외한다.
  실패 전까지 변경하지 않고 성공한 거래만 dirty로 표시한다. 기존 재료·성장·의뢰 처리도 유지한다.
- RpgMenu.Page::Shop 및 Option.tradeOffer: 공통 카탈로그로 상품과 비용/보유량/불가 사유를 만든다.
  B 전환, 위아래 상품, 좌우 배치 수량, Enter 실행. 동전은 각 RPG 메뉴 제목에 표시한다.
  RpgMenu.Notify로 성공/실패를 열린 메뉴 안에 표시해 결과 메시지가 배경 HUD에 가려지지 않도록 한다.
- Prototype.ShopVillage: 월드 좌표에서 (30,7) 2.2타일 또는 각 PostOffice 2.4타일 이내인 마을 ID를 반환한다.
  -1은 열람만 가능하다. ActivateRpg에서 실행 직전에 위치와 거래 조건을 다시 확인한다.
  해당 위치 E는 상점, 원래 두 장터의 C는 제작, 시작 마을 우체국 L은 의뢰를 연다.
  기존 알림이 끝나면 해당 서비스 접근 힌트를 같은 HUD 영역에 표시한다.
- 거래 성공 시 같은 저장 스냅샷에 동전과 아이템을 담고 shop_trade 사건으로 품목/수량/금액/잔액/마을을 기록한다.
  실패 거래는 사건/저장을 생성하지 않는다. 기존 자동저장·백그라운드 저장·종료 합류 경로를 유지한다.
- LegacyState.Version이 허용된 LEGACY_V1~V10 마커만 숫자로 판별하고 각 도입 버전 이상일 때 블록을 읽는다.
  최신은 LEGACY_V10, RPG_PROGRESS_V2는 기존 필드 뒤에 동전을 하나 추가한다.
  RPG_PROGRESS_V1의 동전은 기본0이며 V1~V9 기존 저장·장비·의뢰·재료와 원정 보상을 유지한다.
  전투 LEVEL_ONE_V5/원정 HUNTING_JOURNEY_V2/사회 VILLAGES_V3는 바꾸지 않는다.
  V10으로 처음 기록하기 전 .pre-v10.bak 백업을 보관한다. 작업 중 플레이어 저장 파일은 변경하지 않는다.

정적 검토: 거래 경계/수량/가격 순환, 저장 읽기·쓰기 순서, 호출 연결, 신규 헤더 프로젝트 항목과 서식/diff 검사.
사용자 확인: 위 플레이 안내의 상점 항목. 빌드·테스트·게임 실행과 실측은 수행하지 않는다.
후속 범위는 개별 대화 확장, 다수 의뢰, 스킬 트리, 상점 재고와 변동 시세다.

## 2026-11-30 NPC 대화와 개인 관계

- NpcRelationships.h는 주민 ID별 인사/선물 비트, 선택한 입장, 확인된 의뢰 소식의 기억을 보존한다.
  관계 점수는 이 기억과 성향, 에린의 기존 의뢰평가로 계산하므로 같은 소식을 반복 가산하지 않는다.
  Give는 재료와 기억을 같은 스냅샷에서 갱신하고 실패 시 재료/기억을 변경하지 않는다.
  RpgProgress.CanSpendMaterial/SpendMaterial을 공통 재료 소비 API로 추가한다.
- NpcDialogue.h는 실제 주민 상태·성향·알고 있는 소식·관계에 따른 대사를 만든다. 전역 게시판을 조회하지 않는다.
  관계 -5 이하는 소식 공유를 거절한다. 입장/선물의 비용과 수치, 영구 선택 안내는 메뉴에 표시한다.
- RpgMenu.Context로 서비스 접근/대화 상대/관계 정보를 묶는다. Dialogue 페이지와 기존 메뉴가 같은
  Interface Actor/입력/확인창을 사용한다. 선택 범위는 대화 상대 소실 등 항목 수 변경에도 제한한다.
- Prototype.Interact는 기존 서비스 뒤 가까운 주민의 실제 ID를 대화에 바인딩한다.
  ActivateDialogue는 실행 시 대상과 거리를 다시 확인하고 인사/입장/선물/정보를 처리한다.
  에린의 의뢰 항목은 기존 Journal에 연결하며 중복 보상 경로를 추가하지 않는다.
  J 정보와 모니터링은 총관계, I/L은 에린의 의뢰평가를 구분해 표시한다.
- VillageSociety.FindResident/HoldDialogue/ReleaseDialogue/InPlayerDialogue가 대화 상대를 임시 보류한다.
  AdvanceResidents와 Step의 개인 일정에서 해당 ID만 건너뛰고 다른 사회 갱신/소식 접촉은 계속 진행한다.
  Prototype.CloseRpg와 ToggleRpg가 보류를 해제하며 에린 대화에서 직접 연 Journal만 보류를 이어 간다.
  이 상태는 저장하지 않으므로 실행 파일 종료/재시작 시 동결 NPC가 남지 않는다.
- Prototype.UpdateSociety는 1초 간격으로 주민이 실제 아는 확인된 의뢰 소식만 개인 기억에 반영한다.
  대화 시작 시 선택 주민도 즉시 관측한다. 새 기억만 npc_relationship 사건과 저장 dirty를 만든다.
  인사/선택/선물·정보 열람은 npc_dialogue, 개인 기억 변화는 npc_relationship로 주민/마을 ID와 함께 기록한다.
- 모니터 NPC JSON에 playerRelation/playerStanding/talkingToPlayer를 추가하고 기존 필드/상태 코드는 유지한다.
  외부 예전 메시지는 새 필드 없이도 표시한다. 성능 수치는 측정하지 않는다.
- 저장 순서: LEGACY_V11 기본 필드 → LEVEL_ONE_V5 → HUNTING_JOURNEY_V2 → RPG_PROGRESS_V2
  → VILLAGES_V3 → NPC_RELATIONS_V1 → APPEARANCES_V1 → END.
  이전 V1~V10은 새 기억 없이 읽고 기존 의뢰·재료·성장·동전·외형·사회는 보존한다.
  Read는 기록 수/주민 ID/중복/플래그/입장/의뢰 결과와 기억의 일치를 검사한다. 새 기록은 실제 주민 수 이내다.
  첫 갱신 백업은 .pre-v11.bak이다. 작업 중 플레이어 저장 파일을 열거나 변경하지 않는다.

정적 검토는 호출/저장/관계 중복/재료 소비/임시 보류 해제와 프로젝트 등록/서식/diff 검사다.
빌드·테스트·게임 실행·실제 화면/애니메이션/프레임/밸런스 확인은 사용자 담당이다.
개별 NPC 고유 서사·다수 의뢰·NPC 간 관계·시간별 관계 회복/감소·직업별 확장 스킬은 후속 범위다.

## 2026-11-30 전투 스킬과 3단계 성장

- PlayerSkills.h가 3종 단계/포인트 규칙·마력·개별 대기시간·보호막 잔여 시간과 공통 설명/상태를 관리한다.
  포인트는 레벨1/6/.../41의 총9점이며 I 능력 포인트와 독립이다. 단계2/3은 레벨6/11부터 가능하다.
  Check/CommitCast가 미습득/대기/마력 조건을 공유하고, 실패 시 소비하지 않는다. 단계 투자는 확인 후 확정한다.
- K 메뉴와 Z/X/V 입력을 기존 모달/키 처리에 연결한다. RpgMenu.Context.skills를 읽어 현재 상태와 다음 효과를 표시한다.
  메뉴/비활성 시 전투 dt0과 함께 스킬 시계도 정지하고 마을 플레이 중에는 회복한다.
- LevelOneCombat.CastSkill이 위치/생존/시야/교전 구역/대상을 확인한 뒤 마력과 대기시간을 확정한다.
  공명탄은 기존 탄환 경로, 보호막은 ConfigureSkills와 HurtPlayer의 피해 감소,
  환원은 범위/시야 대상에 대한 실제 피해와 Heal/RemoveDefeatedEnemies 경로를 사용한다.
  자동 공격과 공명탄은 NearestTarget, 탄환과 환원은 ApplyEnemyDamage를 공유한다.
  최소 저장 HP보다 작은 양수 잔량은0으로 정리해 소수 피해 후 유효하지 않은 저장을 만들지 않는다.
- Prototype.ObserveCombat/RecordCombatChanges로 일반 갱신과 즉시 스킬 처치의 학습/처치/보스/성장 사건을 공통 처리한다.
  UseSkill 성공은 skill_cast와 저장 요청, 습득/강화는 skill_learned를 기록한다. 실패 발동은 소비/성공 사건을 만들지 않는다.
- UpdateGameplay에서 글로벌 PlayerSkills.Update를 한 번 호출하고 combat.Update의 마지막 선택 인자로 전달한다.
  지역 Combat 교체/intro 아카이브에 스킬 자원을 복제하지 않으며, OpenSave/Update에서 현재 보호막을 주입한다.
  사망의 RespawnAtPlaza와 R 귀환의 Home은 효과만 취소하고 마력/대기시간을 유지한다.
- 공명탄은 탄환의 transient skill 표시로 금빛, 보호막과 환원은 기존 PlaceRing/Actor/씬 그래프로 표시한다.
  순간 효과 좌표는 청크 상대 WorldPosition을 사용하고 화면 밖 효과는 배치하지 않는다.
  기존 메시/프리미티브 캐시와 후처리 경로를 사용하며 새로운 GPU 리소스/셰이더/외부 의존성을 추가하지 않는다.
- HUD는 마력/사용 상태/남은 보호막과 K 포인트를 표시한다. JSON skills 객체는 mana/wardRemaining과
  ranks/cooldowns 배열(공명탄/보호막/환원 순서)을 제공하고 HTML은 선택적으로 마력을 표시한다.
- 저장 순서: LEGACY_V12 기본 필드 → LEVEL_ONE_V5 → HUNTING_JOURNEY_V2 → RPG_PROGRESS_V2
  → PLAYER_SKILLS_V1 → VILLAGES_V3 → NPC_RELATIONS_V1 → APPEARANCES_V1 → END.
  V1~V11은 기존 블록 순서로 읽고 스킬만 기본값에서 시작한다. 최초 갱신 백업은 .pre-v12.bak이다.
  Read는 단계/레벨/총 포인트/유한 마력·대기시간·보호막 한도와 미습득 대기/효과의 모순을 검사한다.
  순간 탄환/이펙트는 저장하지 않는다. 작업 중 실제 플레이어 저장은 열거나 변경하지 않는다.

정적 검토 범위는 대상/교전 경계, 소비/실제 피해 회복, 저장 호환/지역 전환, 키/Actor/프로젝트 항목과 서식/diff다.
빌드·테스트·게임 실행과 실제 화면/밸런스/FPS 확인은 사용자 담당이다. 모든 스킬 수치와 이름은 시제품이다.
직업별 노드·재분배·추가 스킬/적 대응 패턴·다수 의뢰는 후속 범위로 남긴다.

## 2026-11-30 공통 퀘스트와 레벨 1 연속 의뢰

- QuestCatalog.h가 안정된 ID/선행/보고 조건/자동 시작/목표·힌트·수량/선택별 보상을 정의한다.
  같은 목표 종류로 의뢰를 추가할 때 UI와 저장 필드를 늘리지 않는다. ID·목표 순서와 기존 보상 약속 변경에는 마이그레이션이 필요하다.
- QuestJournal.h가 Dormant/Active/Ready/Completed, 목표 카운터, 선택, 추적 ID와 보스 종류 합집합을 소유한다.
  선행 완료/접근 조건 검증 후 수락/보고하며 Completed는 보상 수령 완료다. 다음 연속 의뢰는 보고 후 자동 시작한다.
  Event는 활성 의뢰에만 집계하고 종류별 목표에서 포화한다. Observe는 방문/기존 스킬/보스 상태를 확인한다.
  마지막 귀환 목표는 ordered=true로 보스3종 이전에 채워지지 않게 한다. 선택은 PrepareChoice를 통해 한 번만 정한다.
- RpgProgress가 QuestJournal을 소유한다. 기존 QuestState/Core/Trust/Objective는 에린 ID에서 계산하는 호환 API이며
  별도 m_Quest를 유지하지 않는다. Craft가 준비 선택을 기록하고 재료/장비를 갱신한다.
  ClaimQuest는 장소·상태·동전 한도를 확인한 뒤 완료와 동전을 바꾸고, Prototype이 반환된 XP를 같은 스냅샷에 반영한다.
  에린의 사회 소식/평가 및 기존 장비 조건은 실제 첫 보고 때만 기존 경로로 연결한다.
- 에린 변환: 0→기록 없음, 1→Active/선택0/목표0, 2→Ready/선택1/목표1,
  3→Ready/선택2/목표1, 4→Completed/선택1/목표1, 5→Completed/선택2/목표1.
  완료 저장을 불러올 때 XP/장비/소식을 다시 지급하지 않는다. 제작만 한 저장은 보고 대기로 이어 간다.
- 레벨1은 orientation→supplies→training→boss_return의4개다. 총 새 보상 XP170/동전110,
  기존 에린 XP80/40·평가+10/-5·비용·장비/제작법과 몬스터 전리품 보상량은 유지한다.
- RpgProgress.StoreMaterial의 실제 수용량/회복 영약 Craft, Prototype의 대화/스킬 성공을 공통 Event에 연결한다.
  LevelOneCombat.TakeRegularDefeats는 표시용 평생 처치 수 상한과 독립인 실제 처치 델타다.
  ObserveQuests는 일반 갱신과 즉시 스킬 처치 후 공통 경로에서 델타를 한 번 소비하고 현재 보스 비트를 합친다.
  OpenSave는 활성 저장 지역과 첫 지역을 선택 전후 확인해 구버전에서 복원 가능한 보스 기록을 보존한다.
  미수용 드랍/실패 스킬/상점 구매는 채집·사용 목표로 세지 않는다. 보유 스킬은 상태 목표라서 미리 배워도 막히지 않는다.
- L 수첩은 좌우 의뢰·위아래 실행/추적 항목을 고른다. 기존 좌우 입력 경로를 재사용한다.
  에린 대화는 해당 ID로 선택한다. RpgMenu.Context의 접근/목적지 값을 UI와 실행에서 다시 확인한다.
  HUD는 추적 의뢰·수량·다음 동선/거리를, 현재 지역 미니맵은 보라색 목표를 표시한다.
  위치는 Prototype.QuestTarget이 게임 맵에서 해석하고, 고정 위치가 없는 목표는 행동 안내로 표시한다.
- 퀘스트 변경 ID를 프레임 내 중복 없이 모아 quest_updated/quest_ready를 기록한다. 수락/보고는 개별 사건이다.
  JSON quests는 값으로 캡처한 ID/상태/선택/수량/보상/목적지/추적 정보를 게시한다. 기존 JSON 필드와 콘솔 형식은 유지한다.
- 저장 순서: LEGACY_V13 기본 필드 → LEVEL_ONE_V5 → HUNTING_JOURNEY_V2 → RPG_PROGRESS_V3
  → QUEST_JOURNAL_V1 → PLAYER_SKILLS_V1 → VILLAGES_V3 → NPC_RELATIONS_V1 → APPEARANCES_V1 → END.
  QUEST_JOURNAL은 RpgProgress.Write/Read 내부에서 처리한다. V1/V2 RPG 블록은 옛 정수 상태를 읽어 에린만 변환한다.
  V1~V12 바깥 저장 읽기를 유지하고 최초 갱신 전 .pre-v13.bak 보관. 실제 플레이어 저장은 작업 중 열거나 변경하지 않는다.
  Read는 ID/중복/단계/목표 수·상한/순서/선행 완료/선택과 목표·장비·보스 기억의 일치를 검사한다.

정적 검토: 여섯 에린 상태 변환, 기존 보상 비중복, 준비/보고/다음 시작, 지갑 한도와 XP/동전 단일 스냅샷,
목표별 이벤트/스킬·처치 델타·지역/사망 유지, 선택·추적·메뉴/미니맵 연결 및 프로젝트 등록/서식/diff.
빌드·테스트·게임 실행과 실제 동선/밸런스/화면/FPS 검증은 사용자 담당이다. 수치·명칭은 시제품이다.

## 2026-12-01 Visual Studio 연쇄 컴파일 오류 수정

- 사용자가 생성한 SimpleGame/Debug/SimpleGame.log에서 첫 오류는 RpgMenu.h(228)의 C2513이었다.
  같은 로그의 오류 90개는 모두 RpgMenu.h에 보고되었으며 이 수치는 재빌드 후 오류 수가 아니다.
- SimpleGame.cpp가 Windows.h를 먼저 포함하고 Windows SDK minwindef.h가 near를 빈 매크로로 정의한다.
  대화 옵션의 const bool near 선언에서 변수명이 사라져 뒤의 조건식·초기화 목록까지 연쇄 구문 오류가 발생했다.
- 지역 변수와 모든 참조를 speakerInRange로 변경했다. Windows 매크로나 시스템 헤더는 변경하지 않았다.
  프로젝트 소유 코드에서 동일한 매크로 이름의 식별자가 남지 않았는지 정적으로 확인했다.
- clang-format --dry-run --Werror와 git diff --check를 통과했다.
  빌드·테스트·게임 실행은 수행하지 않았다. 사용자가 재빌드 후 남는 오류와 NPC 대화 동작을 확인한다.

## 2026-12-01 60 FPS 목표 성능 개선

- 사용자의 최신 Debug/Logs/render-2026-12-1-0-6-17-16336 로그를 읽었다.
  focused=1/resumed=0/elapsed_ms>=3000인 926행의 cpu_draw_ms 평균16.76/p95 22.38,
  world_ms 평균8.85, prepare_ms 2.60, ui_ms 3.21이었다. save_snapshot_ms는 약270.55ms다.
  이 수치는 수정 전 기존 로그이며 신규 실행이나 수정 후 결과가 아니다.
- BoundedCache.h가 항목 수/추정 payload 바이트로 제한한 LRU를 공용 제공한다.
  ModelRenderer.PoseOffset은 원본 포즈와 팔레트를 프레임 간 재사용하고,
  GPU 오프셋은 매 프레임 초기화한다. 기존30Hz 샘플·전환/루프/루트/점프 키를 유지한다.
  캐시 적중/팔레트 생성/바이트를 CSV에 추가하여 재사용 효과와 비용을 구분한다.
- FontAtlas.Layout/Fit은 문자열 변환·글자별 폭/배치·말줄임을 캐싱한다.
  Renderer.Text는 위치/색 변환만 적용한다. 씬은 고유 order가 있는 비교를 유지해
  stable_sort를 sort로 바꾸고 프레임별 정렬 임시 할당을 줄인다.
- LegacyState.SaveSnapshot은 게임 상태를 값으로 캡처하고 SaveWriter에 순수 직렬화 작업을 넘긴다.
  작업은 live state를 읽지 않는다. HuntingJourney.SnapshotForSave는 저장 필드만 복사한다.
  저장 포맷/정밀도/백업/최신 대기 요청 교체/재시도/종료 시 최종 시도는 유지한다.
  직렬화와 이전 캡처 해제는 writer mutex 밖에서 수행한다.
  save_capture_ms와 serialize_ms/save_write_ms로 복사·문자열 생성·파일 쓰기를 구분한다.
- PostProcessing/ModelRenderer의 glGetUniformLocation과 고정 sampler 설정을 초기화로 옮긴다.
  후처리 필터 프로그램/threshold는 한 Composite에 한 번 설정하며 화면 효과를 유지한다.
- 기본 VSync=0/60 FPS 소프트웨어 제한. FrameDeadlineWaiter가 고해상도 타이머와 입력 대기로
  남은 마감 시간만 기다린다. 일반 타이머/GLFW 대기 fallback을 제공하고 실제 선택을 기록한다.
  명시적 --vsync=1은 주사율 동기화로 기존처럼 별도 소프트웨어 제한을 사용하지 않는다.
- CSV 스키마6, 콘솔 요약 유지, 프로젝트/필터 등록과 두 실행 안내를 갱신했다.
  성능_개선_60FPS_리포트.txt에 기존 측정/원인/수정/사용자 확인 방법과 남은 후보를 기록한다.

정적 검토 항목: 캐시 키/유효기간/메모리 제한, 저장 스트림 토큰·블록/스냅샷 소유권·스레드 경계,
요청 교체/실패 재시도/종료, 타이머 해제·입력·포커스/최소화, CSV 열/프로젝트/서식/diff.
저장 출력 구문의 토큰250개가 기존과 일치하고 CSV 헤더/출력49열 및 프로젝트/필터 등록을 확인했다.
clang-format --dry-run --Werror와 실제 dev의 git diff --check를 통과했다.
빌드·테스트·게임 실행과 변경 후 FPS 측정은 수행하지 않는다. 실제60 FPS 유지 여부는 사용자 확인이다.

## 2026-12-01 최신 로그 재확인과 청크/모니터링 드랍 개선

- dev와 두 워크트리에서 최신은 00:06 실행/스키마5 로그뿐이었다. d8b5a12(00:29) 이후
  로그가 없어 직전 최적화 적용 후60 FPS 유지 여부는 판정할 수 없다.
  도구의 기존 nearest-rank 방식/전면·복귀 제외/시작 제외0 설정으로926프레임을 읽었다.
  FPS53.19, 간격 p95 24.965/p99 58.394/최대277.710ms, 18ms초과276프레임이었다.
- frame241/794의 Actor 증가와 sync29.862/42.729ms, frame922의 감소와59.141ms를 확인했다.
  지면256개를 청크 Actor로 묶어 생성·순회·정렬 대상을 줄인다. 개별 소품의 이름은 유지하며
  부모 chunk와 좌표 x/y로 바꿔 기존 tile 부모+0/0과 같은 위치/배율을 얻는다.
  DrawGroundChunk는 기존 색/격자/도형을 사용하고 지면만 정확한 크기로 컬링한다.
  ResolveHarvestedTile을 At/소품 배치가 공유하여 채집 상태를 한 경로로 적용한다.
- SceneGraph.EraseSubtree는 삭제할 트리를 포인터로 한 번 순회한다. 생존 부모의 링크만
  Unlink하고 자식마다 형제 벡터를 검색/재배열하지 않는다. 인덱스 삭제/동기화 집합 정리는 유지한다.
- PublishMonitoring은 주택마다 Owner를 반복 호출하던 경로를 없애고 주민 순회에서
  주택 소유/인구/입주 예약을 채운다. 기존 JSON 필드와 이사 중 소유/예약 의미를 보존한다.
  옛 로그의 약1초 주기 update35~44ms는 이 경로의 후보이며 monitor_ms 실측으로 확인해야 한다.
- 갱신을 gameplay/society/monitor로 계측하고 이번 Sync의 Actor 생성·삭제 수와 수집된 가시 수를
  CSV 스키마7에 추가한다. 초기 로그에 compiled_at을 남겨 오래된 실행본과 구분한다.
- 기존 tools/analyze_render_log.py를 재사용·확장했다. --latest 디렉터리, 스키마 판별/오래된 실행 경고,
  목표 프레임 예산·허용 지연 분포, 새 계측 열과 느린 프레임의 세부 원인을 보고한다.
  기존 입력/기본 시작120프레임 제외/배경·복귀 필터/nearest-rank 백분위는 유지한다.
  로그 분석 도구는 기존 로그에 실행했다. 게임 코드/테스트/빌드/새 실행은 수행하지 않았다.

정적 검토: 소품 변환/이름·변형 선택·격자/채집 무효화, 부모·자식 삭제와 stale 목록,
모니터링 소유/예약/인구 의미, 계측 시간 범위·CSV 열, C++14 서식/프로젝트 항목과 diff.
사용자 확인: 새 청크 출입/귀환/최대 줌·격자/채집/이사와 JSON, 스키마7의 갱신/동기화 드랍 및 실제 FPS.
실행 로그의 측정과 이번 수정 후 결과를 혼동하지 않으며, 상세 수치는 성능_개선_60FPS_리포트.txt에 기록한다.
정적 확인 완료: 지면 색/격자/도형469토큰 일치, CSV 헤더/출력55열 일치, 수정 C++의 기존 프로젝트 등록,
하위 삭제에서 Unlink/Remove 반복 없음, Python 구문/기존 로그 분석 및 C++ 서식/공백 검사를 확인했다.
