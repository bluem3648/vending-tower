# 자판기 캐릭터 액션 모션 후보

지금 들어간 모션(`A_VT_*`) 말고, 더 넣을 수 있는 싸움 모션 목록이다. 팀원 B가 기술을 늘리거나 바꿀 때 여기서 고른다.

- **Meshy**: 이미 리깅된 캐릭터(rig task `01a29711-3709-7774-b900-52f29fe70970`)에 바로 붙일 수 있다. 하나에 3크레딧, 30fps 변환 포함. 미리보기 GIF 링크를 열어 보면 된다.
- **Mixamo**: Adobe 로그인이 필요해서 받지는 않았다. 아래 이름으로 검색하면 나온다. 받을 때는 "In Place" 체크, 30fps, Without Skin으로 받고, 스켈레톤이 달라서 언리얼에서 IK Retargeter로 `SKEL_VT_Vending`에 옮겨야 한다.
- 어느 쪽이든 받은 뒤 `build_vending.py`의 `CLIP_NAMES`에 넣고 다시 돌리면 몸통 고정·크기·방향이 자동으로 맞춰진다.

## 이미 들어간 것

| 이름 | Meshy id | 원본 |
|---|---|---|
| `A_VT_Idle` | 0 | Idle |
| `A_VT_Walk` | 613 | Casual Walk (in place) |
| `A_VT_JumpStart / Loop / Land` | 466 | Regular Jump (3개로 나눔) |
| `A_VT_Punch` | 192 | Right Jab from Guard — 타격 20프레임 |
| `A_VT_Kick` | 209 | Boxing Guard, Right Straight Kick — 타격 25프레임 |
| `A_VT_HitReact` | 178 | Hit Reaction |
| `A_VT_Victory` | 88 | Chest Pound Taunt |

## Meshy 후보 (추천순)

미리보기: `https://cdn.meshy.ai/webapp-assets/feature-demo/animation/preview/biped/<key>.gif`

### 펀치
| id | 이름 (key) | 쓰임 |
|---|---|---|
| 210 | Boxing Guard, Prep Straight Punch (`Boxing_Guard_Prep_Straight_Punch`) | 묵직한 정권. 강펀치용 |
| 194 | Right Uppercut from Guard (`Right_Uppercut_from_Guard`) | 어퍼컷. 위로 띄우는 기술 |
| 193 | Left Hook from Guard (`Left_Hook_from_Guard`) | 왼손 훅 |
| 191 | Left Jab from Guard (`Left_Jab_from_Guard`) | 빠른 왼손 잽 |
| 214 | Punch Forward with Both Fists (`Punch_Forward_with_Both_Fists`) | 양손 밀치기. 병맛 필살기 |
| 96 | Kung Fu Punch (`Kung_Fu_Punch`) | 쿵푸 정권 |
| 198 / 200~205 | Punch Combo, Punch Combo 1~5 (`Punch_Combo_*`) | 연타 콤보 |
| 90 | Counterstrike (`Counterstrike`) | 받아치기 |
| 93 | Dodge and Counter (`Dodge_and_Counter`) | 피하고 반격 |
| 212 | Elbow Strike (`Elbow_Strike`) | 팔꿈치 |
| 94 | Flying Fist Kick (`Flying_Fist_Kick`) | 점프 주먹 |

### 발차기
| id | 이름 (key) | 쓰임 |
|---|---|---|
| 206 | Spartan Kick (`Spartan_Kick`) | 앞차기로 밀어내기. 탑 부수기에 딱 |
| 207 | Roundhouse Kick (`Roundhouse_Kick`) | 돌려차기 |
| 649 | Lunge Roundhouse Kick, in place (`Lunge_Roundhouse_Kick_inplace`) | 돌려차기 (제자리 버전) |
| 215 | High Kick (`High_Kick`) | 하이킥 |
| 218 | Step-in High Kick (`Step_in_High_Kick`) | 들어가며 하이킥 |
| 216 | Lunge Spin Kick (`Lunge_Spin_Kick`) | 회전 발차기 |
| 213 / 217 | Leg Sweep / Sweeping Kick | 다리 걸기 (낮은 판정) |
| 211 | Boxing Guard, Step Knee Strike (`Boxing_Guard_Step_Knee_Strike`) | 니킥 |
| 103 | Simple Kick (`Simple_Kick`) | 가벼운 발차기 |

### 피격·다운
| id | 이름 (key) | 쓰임 |
|---|---|---|
| 174~176 | Face Punch Reaction, 1, 2 | 얼굴 맞음 (피격 변형) |
| 179 | Hit Reaction 1 | 피격 변형 |
| 173 | Slap Reaction | 뺨 맞음. 병맛 |
| 172 | Electrocution Reaction | 감전. 자판기라 웃김 |
| 608 | BeHit FlyUp, in place (`BeHit_FlyUp_inplace`) | 날아감 |
| 187 / 190 | Knock Down, Knock Down 1 | 다운 |
| 181 | Electrocuted Fall | 감전되며 쓰러짐 (패배) |

### 가드·회피
| id | 이름 (key) | 쓰임 |
|---|---|---|
| 138~146 | Block1 ~ Block10 | 막기 |
| 156 / 157 / 162 / 164 | Stand Dodge, 1, 2, 3 | 제자리 회피 |
| 158~161 / 163 | Roll Dodge, 1~4 | 구르기 |

### 대기·도발
| id | 이름 (key) | 쓰임 |
|---|---|---|
| 89 | Combat Idel (`Combat_Stance`) | 싸움 대기 자세 (싸움 단계 Idle로 바꾸기 좋음) |
| 609 | Boxing Practice, in place | 섀도복싱 대기 |
| 20 / 21 → 688 / 689 | Walk Fight Back / Forward (in place) | 가드 올리고 걷기 |

## Mixamo 후보 (검색어)

로그인해 주시면 받아서 리타깃까지 하겠다. 아래는 Mixamo에서 검색할 이름이다.

| 분류 | 검색어 |
|---|---|
| 펀치 | `Hook Punch`, `Cross Punch`, `Jab Cross`, `Uppercut`, `Punch Combo`, `Fist Fight` |
| 발차기 | `Mma Kick`, `Roundhouse Kick`, `Hurricane Kick`, `Flying Kick`, `Front Kick` |
| 피격·다운 | `Head Hit`, `Stomach Hit`, `Knocked Out`, `Getting Up`, `Falling Back Death` |
| 가드 | `Center Block`, `Body Block`, `Boxing Idle` |
| 도발·승리 | `Taunt`, `Victory Idle`, `Victory`, `Chicken Dance` (병맛 승리) |
