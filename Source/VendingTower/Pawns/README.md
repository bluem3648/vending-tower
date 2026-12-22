# 탐색·쌓기 Blueprint 연결

UE 5.8에서 Items와 Pawns를 함께 빌드한 뒤 `BP_VT_GhostPawn`의 부모를 `AVTGhostPawn`으로, `BP_VT_CranePawn`의 부모를 `AVTCranePawn`으로 지정한다. GameMode에서 각 단계에 해당 BP를 스폰하고 플레이어 컨트롤러가 소유하도록 Possess한다.

## 컨트롤러

- `BP_VT_PlayerController`의 네이티브 부모는 `AVTPlayerController`다. GameState가 단계 변경을 각 컨트롤러에 전달한다.
- 클래스 기본값의 `PhaseMappings`에서 Explore에 `IMC_VT_Ghost`, Stack에 `IMC_VT_Crane`을 연결한다.
- `MoveAction`, `LookAction`, `MouseLookAction`에는 템플릿의 Axis2D 액션을 연결한다. 이동은 X가 좌우, Y가 전후다. 탐색 단계에는 `JumpAction`(Space), `DashAction`(Shift), `HookAction`(Q)도 매핑한다.
- `ConfirmAction`에는 좌클릭, `DropAction`에는 좌클릭 또는 Space를 매핑한 Boolean 액션을 연결한다. 같은 입력을 처리하는 BP 이벤트와 템플릿 매핑 추가 로직은 제거한다.

## 고스트

- `AVTVendingCharacter`를 상속해 싸움과 똑같이 움직인다. 탑 자리를 보여 주는 원판이 조준 방향 `PlateDistance`(3.5m) 앞에 수평으로 떠 있고, 더 가까운 물건이 있으면 그 위로 당겨진다. 경사 70도 이하인 면이 한쪽이라도 받치고, 판이 70% 이상 드러나고, 싸울 때 캐릭터가 옆에 설 수 있으면 초록색(설치 가능), 아니면 빨간색이다. 확정한 자리에는 파란 판이 남는다. 쌓기 화면은 판이 가장 길게 드러난 면을 정면으로 본다(`FindStackYaw`). `Buildable` 태그는 필요 없다. 이동 범위는 맵의 `VTExploreBounds` 트리거 박스를 쓴다. 높이는 탐색자가 마지막으로 선 바닥에서 점프 공격이 닿는 데까지이고, 더 높아도 바로 옆에 2단 점프로 올라설 발판이 있으면 된다(가게 앞 경사 천막).
- 원판 대신 프리뷰 메시를 지정할 수 있다. 프리뷰 머티리얼은 벡터 파라미터 `Color`로 색을 받는다. 바닥 지점에 보이는 원판의 기본 지름은 100cm다. BP 시각 컴포넌트는 BeginPlay 전에 구성하고 충돌을 끈다.
- 서버 GameMode에서 고스트를 제거하기 전에 `GetTowerAnchor`를 읽어 해당 월드 좌표에 Yaw 0으로 탑을 스폰한다. 저장된 확정 위치, 마지막 유효 후보, 마지막으로 서 있던 바닥 순으로 사용한다.

## 크레인

- 서버에서 탑의 Actor Owner를 해당 플레이어 컨트롤러로 설정한다. 크레인 Spawn Actor 노드의 `Tower` 핀으로 탑을 전달하거나 스폰 직후 서버의 `SetTower`를 호출한다.
- 탑 BP의 `ItemTypes`에 `DT_VT_ItemTypes`를 연결한다. 크레인도 해당 탑에서 미리보기 데이터를 읽는다. 행 타입은 `FVTItemType`이며 행 이름은 `Can`, `Snack`, `PetBottle`, `GlassBottle`이다. 메시의 피벗을 바닥 면 중앙에 둔다. 테이블이나 메시가 준비되기 전에는 엔진 기본 박스와 실린더를 쓴다.
- `CraneMesh`에 아트 메시를 지정할 때는 기본 박스용 상대 스케일과 위치를 메시 규격에 맞춘다. `HangingItem`은 종류의 복제 갱신에 맞춰 교체된다. 카메라의 화면 좌우는 Y축이며 `SpringArm`과 `Camera`에서 구도를 조절한다.
- 기본값은 흔들림 ±60cm, 주기 1.6초, 재장전 0.8초, 드롭 높이는 탑 상단에서 250cm다. 크레인 위치는 각 피어에서 복제된 탑을 기준으로 산출한다. 탑의 `GetTopZ()`는 클라이언트에서도 복제된 상태를 읽을 수 있어야 한다.

## 확인

- UE 자동화에서 `VendingTower.Pawns.Ghost.AnchorValidation`을 실행한다.
- 2인 리슨 서버 PIE에서 호스트와 원격 클라이언트 모두 자기 고스트만 보이는지 확인한다. 좁은 틈이나 가파른 곳의 원판은 빨간색이어야 한다. 평지에서 후보와 재확정을 각각 확인하고 Stack 전환 시 탑이 해당 위치에 생기는지 본다.
- Stack에서 드롭 한 번당 아이템이 한 번만 생성되고, 매달린 아이템이 숨었다가 장전 후 돌아오는지 확인한다. 탑이 높아지면 두 창에서 크레인과 카메라도 상승해야 한다. 다른 플레이어의 탑을 연결한 크레인과 Stack이 아닌 단계의 드롭 요청은 서버가 거절해야 한다.
