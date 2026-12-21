# 탑과 아이템 Blueprint 연결

1. UE 5.8에서 `Content/VendingTower/Items/`에 `AVTTower`의 자식 `BP_VT_Tower`와 `AVTStackItem`의 자식 `BP_VT_StackItem`을 만든다. 탑의 Class Defaults에서 `StackItemClass`를 `BP_VT_StackItem`으로 지정한다.
2. 같은 폴더에 [DT_VT_ItemTypes.csv](DT_VT_ItemTypes.csv)를 DataTable로 가져오고 Row Structure를 `VTItemType`으로 선택한다. 탑의 `ItemTypes`에 지정한다. 아트 메시가 준비되면 각 행의 `Mesh`에 지정한다. 메시 피벗은 바닥 중앙, 크기는 행에 지정한 cm 기준이다. 빗나간 아이템의 물리 연출에 쓰려면 메시의 단순 콜리전을 설정한다. 테이블이 없거나 행이 비어 있거나 잘못된 경우 해당 종류의 기본값을 사용한다. 유효한 행의 `SpawnWeight`가 0이면 추첨에서 제외하며, 합계가 0이면 Can을 선택한다.
3. GameMode에서 지면 위치, 회전 0, 스케일 1로 탑을 스폰하고 Spawn Actor의 Owner 핀에 소유 `BP_VT_PlayerController`를 지정한다. 크레인의 `Tower`에는 같은 탑을 전달한다. 크레인 미리보기는 `GetItemType`에서 행의 메시와 크기를 읽을 수 있다.
4. 서버에서 탑을 생성한 직후 `OnHeightChanged`를 A의 PlayerState 갱신 이벤트에 바인딩하고 PlayerState 높이의 초깃값을 0으로 설정한다. 이벤트 값은 아이템 높이 합이다. 크레인에서 사용하는 `GetTopZ()`는 여기에 받침대 높이와 탑의 월드 Z를 더한다. 클라이언트의 높이 알림은 UI에서 사용할 수 있다. PlayerState 쓰기는 서버에서만 한다.
5. 컨트롤러의 `ShowLandingGrade`가 로컬 HUD에 판정을 전달한다. 아이템의 `ReceiveHPChanged`에서는 `NewHP / NewMaxHP`로 머티리얼을 갱신한다. 탑의 `ReceiveItemBroken`에서 전달받은 월드 위치에 파괴 이펙트를 재생한다. 기본 착지 메시 이동과 빗나간 아이템 애니메이션은 C++에서 시작한다.

## 탑 타격 연출

상대 탑과 중앙 광장의 테스트 탑은 같은 연출을 쓴다. 맨 위 아이템이 공격 방향으로 기울었다가 돌아오며, 충돌 위치와 탑 높이는 그대로 유지된다. 탑만 맞히면 카메라는 움직이지 않는다.

| 판정 | 흔들림 | 파편 | 소리 |
|---|---|---|---|
| 콤보 1~3타 | 0.18초 | 5개 | 재질별 일반 타격음 |
| 콤보 4타와 F | 0.24초 | 9개 | 재질별 강타음 |
| 남은 체력 소진 | 즉시 제거 | 15개 | 재질별 파괴음 한 번 |

캔에는 은색 금속 조각, 과자에는 노란 부스러기, 페트병에는 파란 플라스틱 조각, 유리병에는 연두색 파편이 튄다. 파편은 각 기기에서 잠시 표시되며 충돌이나 피해 판정에 참여하지 않는다. 음원은 `Art/Source/Audio/gen_audio.py`의 `tower_strike`에서 조정한다.

## 테스트

`VendingTower.Items.ImpactFeedback`은 네 종류의 타격음과 강타음, 파괴음 로드, 파편 수와 충돌 여부, 타격 후 메시 위치 복원을 확인한다.

Session Frontend에서 `VendingTower.Items`를 실행한다. 착지 임계값의 양쪽, 이동한 받침점, 가중치 경계와 0 가중치, 착지 HP, 단계 제한, 자기 탑 보호, 피해 및 파괴 후 높이를 검사한다.

2인 리슨 서버 PIE에서 두 창의 탑을 비교한다. 판정 UI가 떨어뜨린 플레이어에게만 뜨는지, Miss에서 높이가 그대로인지, 싸움 중 상대 탑의 어느 층을 맞혀도 맨 위 HP가 먼저 줄어드는지 확인한다. 탑의 목록과 개별 아이템 참조는 복제 도착 시간이 다를 수 있으므로 HUD 높이는 `TowerHeight`를 사용한다.
