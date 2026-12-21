# 전투 Blueprint 연결

1. `Content/VendingTower/Characters/`에 `BP_VT_VendingCharacter`를 만들고 부모를 `AVTVendingCharacter`로 지정한다. GameMode는 Fight 전환 때 각 플레이어에게 이 BP를 소환해 Possess하고 서버에서 각 `AVTPlayerController`에 `SetGameplayPhase(Fight)`를 호출한다. Result에서도 각 컨트롤러에 `SetGameplayPhase(Result)`를 호출한다. 이 호출로 이동이 멈추고 전투 입력이 해제된다.
2. `BP_VT_PlayerController`의 `VT | Input`에서 Move, Look, Mouse Look, Jump에 템플릿 입력 액션을 지정한다. Punch, Kick에 Digital 타입 `IA_VT_Punch`, `IA_VT_Kick`을 지정한다. `Phase Mappings`의 Fight에 `IMC_VT_Fight`를 넣어 WASD, 마우스, Space, 마우스 좌클릭(펀치), 우클릭(발차기)을 연결한다. Move와 Look 계열 값은 Axis2D다. 복제한 BP에서 작업하는 경우 기존 입력 이벤트와 BeginPlay의 매핑 추가를 제거한다.
3. 기본 큐브는 충돌 없이 180cm 높이로 표시된다. 자판기 스켈레탈 메시를 지정하면 `PlaceholderMesh`의 Visible을 끈다. 스켈레탈 메시의 기본 위치는 캡슐 바닥이며 정면은 +X다. 마네킹을 임시로 쓰면 필요에 따라 메시 회전을 보정한다. 공격 방향은 이동으로 회전한 캐릭터 몸통의 수평 정면이다.
4. AnimBP에서 걷기와 점프의 출력 뒤에 `DefaultSlot`을 연결하고 `AM_VT_Punch`, `AM_VT_Kick`도 같은 슬롯을 쓴다. BP의 `VT | Combat`에서 각 공격의 Montage에 연결한다. 몽타주 Notify 트랙에서 C++ 노티파이 `AN_VT_Hit`를 추가하여 지정된 타격 프레임에 놓는다. 타격은 해당 서버 몽타주 인스턴스에서 한 번만 처리한다. 서버 오프스크린 노티파이가 진행되도록 Mesh의 Visibility Based Anim Tick Option을 `Always Tick Pose`로 유지하고, 이동은 CharacterMovement가 담당하도록 인플레이스 애니메이션을 사용한다.

몽타주가 비어 있거나 재생할 수 없거나 `AN_VT_Hit`가 비어 있는 경우 서버에서 기본 0.2초 뒤 타격한다. 타격 전에 몽타주가 종료되면 해당 타격을 취소한다. 펀치·발차기는 쿨타임을 각각 계산하며 한 공격의 타격을 기다리는 동안 새 공격 입력을 받으면 무시한다. 쿨타임은 서버가 공격을 승인한 시점부터 센다. 서버가 승인한 몽타주는 리슨 서버에서 직접 재생하고 클라이언트에는 멀티캐스트로 전달한다. 위치와 넉백은 CharacterMovement 복제를 사용하며 HP와 높이는 탑과 아이템 코드가 복제한다.

서버의 구체 스윕에는 쿼리 충돌이 켜진 스택 아이템과 상대 캐릭터가 포함된다. 아이템의 Actor Owner는 탑, 탑의 Actor Owner는 `AVTPlayerController`여야 한다. 상대 탑의 여러 아이템이 같은 스윕에 걸려도 맨 위 아이템에 한 번만 대미지를 적용한다. 아레나에서 공격을 막는 벽은 쿼리 충돌과 Visibility Block을 설정한다.

## UE 5.8 검증

- 에디터 Automation에서 `VendingTower.Combat.FallbackAndResult`를 실행한다. 몽타주가 없을 때의 타이머 예약, 타격 전 공격 중복 방지, 펀치 넉백, 개별 쿨타임, Result 전환 후 타격 차단을 확인한다.
- PIE 2인 리슨 서버에서 양쪽 조작, 카메라와 점프, 두 화면의 몽타주와 넉백을 확인한다. 호스트 화면 밖에서 클라이언트가 공격해도 판정되는지 확인한다.
- 자기 탑과 상대 탑 아이템을 각각 공격한다. 상대 탑은 아래층을 맞혀도 최상층 HP만 감소하며 한 공격으로 여러 아이템을 맞혀도 한 번만 감소해야 한다. 벽 뒤 상대에게 판정이 닿지 않는지 확인한다.
- 펀치·발차기 몽타주를 각각 시험한다. 같은 몽타주에 노티파이를 두 개 넣어도 한 번만 타격하고, 몽타주를 비우면 대체 타이밍이 동작해야 한다. 타격 프레임 또는 대체 타이머 직전에 Result로 바꾸면 양쪽 캐릭터가 정지한 뒤 HP와 넉백에 추가 변화가 없어야 한다.
