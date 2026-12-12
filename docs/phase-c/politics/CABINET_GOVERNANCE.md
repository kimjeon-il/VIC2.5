# VIC2.5 정치와 내각

이 문서는 현재 플레이 범위와 과거 정치 설계의 차이를 기록한다. 선거와 법률은 기존 P1~P5 원장에서 처리하고, 새 캠페인은 행정수반과 각료를 이 원장에 연결한다. 과거 설계 문서에 남은 세부 절차를 기본 구현 범위로 해석하지 않는다.

## 게임에서 확인하기

- **A 산업·가계·재정**에서 **정치·내각**을 연다. 군주가 행정수반을 겸한다. 재무부 행에서 후보를 선택하면 역량, 소속, 현행법 지지 여부와 예상 집행 효율을 볼 수 있다. 제청으로 하루를 진행한 뒤 다음 날을 시작하면 발효 여부가 결정된다.
- **A 입법 시범판**에서 이틀 진행하면 총선 결과가 나온다. 의석과 정부는 따로 결정한다. 관리내각은 자발적으로 개각할 수 없다. 현 연정에 실제 과반 의석이 있으면 신임 확인을 거쳐 다음 날 정식 내각을 구성할 수 있다. 불신임으로 실각한 총리는 이 방법으로 유임할 수 없다.
- **A 교육 시범판**에서 공립학교법을 시행한다. 현지에서 일하는 두 명과 실제 시설이 있는 지역에서만 집계 교육 접근성이 오른다. 관리내각 상태라 새 부처가 공석이면 기존 조직이 일부 업무를 계속한다.
- **A 공동 캠페인**에서 상대국 B의 의석과 내각을 열람할 수 있다. B의 정부는 같은 인물 자격과 실제 의석을 사용해 자율적으로 구성한다. B의 상시 조약 검토는 현직 수반이 맡는다. 이름이 지정된 개인에게만 위임한 권한은 이전되지 않는다.
- 의회와 직위 자료가 없는 구형 저장·일부 시범판은 기존 경로를 유지한다. 역사 지리 미리보기에 가상 정당이나 정치인을 추가하지 않는다.

터미널의 `vic25_play --panel-stdio`에서도 같은 명령을 사용한다. 아래 두 명령 묶음은 각각 새 시범판으로 시작한다.

```text
new ECONOMY-A
minister finance A-C11
step 1
new LAW-A
step 2
confirm-cabinet
step 1
```

## 권한과 일간 처리

| 영역 | 현재 규칙 |
|---|---|
| 행정부 | 군주 친정과 대통령제는 겸직한다. 신임형 군주제, 의원내각제, 사회군주제와 평의회는 수반을 분리한다. 신정·족장·기업·식민 통치는 별도 임명직을 명시할 수 있다. 겸직 시 구형 정부 필드도 같은 인물 ID를 가리킨다. |
| 입법부 | 무의회·단원·양원과 기존 의결 정족수를 유지한다. 양원제의 상원 표결, 국가원수의 거부권과 재의결, 불신임 및 선출 의회의 공공사업 지출 한도 승인은 기존 절차를 따른다. |
| 사법부 | 법률이 정한 행정부 종속·제한적 독립·독립을 계약, 임금채권 등 기존 집행 경로에 반영한다. 자료가 없으면 미지정으로 표시한다. |
| 선거 | 총선, 상원, 국가원수, 지방의회와 지방 수반은 각각의 일정·임기·중임 제한을 사용한다. 다수대표와 비례대표, 조기해산, 실제 유권자의 참여·득표·의석 산식을 유지한다. 지방 수반 선거에도 해당 지역 주민만 참여한다. |
| 정당 | 이익집단의 여러 정당에 대한 지지와 공식 소속을 구분한다. 법적 일당제와 선거 이력에서 관찰한 일당우위·양당·다당 구도를 구분한다. |
| 내각 | 9단계에서 인사 권한, 신임, 해산·정부 개편 금지, 중복 보직을 확인한다. 다음 날 0단계에서 정부·법률 변경을 반영한 뒤 다시 확인한다. 수반 또는 정부가 바뀌어 명령이 유효하지 않으면 취소한다. |

공석은 실제 인물 원장과 국내 성인 POP에 연결된 후보로만 채운다. 시범판은 개시 시 기존 주민 최대 12명에 인물 ID와 분야·성향을 지정한다. 인구나 임금을 추가로 생성하지 않는다. 기본 추천은 전문 분야, 교육·직업 숙련, 시행법과의 일치 여부, 연정 소속과 인기도를 사용한다. 동점은 인물 ID 순서로 결정한다. 망명·비활성·주민 근거 소멸 시 공석으로 돌린다. 집계 인구 감소로 실제 자리가 부족해진 경우에만 인물 ID 순으로 부족분을 정리한다. 집계 인구에서 개별 사망자를 식별할 수는 없다.

기존 저장은 내각 확장이 없으면 종전 직위와 기관 단계로 복원한다. 새 저장은 `VIC25_PHASEC_MINISTRIES_1`에 인물 참조, 전문 분야와 정당, 현직자, 발효 대기 인사를 기록한다. 주민 근거가 사라진 기록이 있을 때만 `VIC25_PHASEC_RETIRED_CANDIDATES_1`을 추가한다.

## 집행 효율과 서비스

- 역량은 직업 숙련에 두 배, 문해율에 한 배 가중치를 두고 평균을 낸 뒤 전문 분야가 일치하면 20점을 더한다. 상한은 100점이다. 집행 효율은 74%에 역량 1점당 0.24%p를 더하고 법률 선호에 따라 ±2%p를 적용한다. 공석은 70%다. 이 수치는 시범판의 조정 가능한 기본값이다.
- 법이 허용한 시설의 실제 정원과 비파업 현지 인력, 운영자 또는 국고의 자금, 체불 여부, 지역 접근성과 필요한 물자가 상한을 정한다. 의료는 의약품과 이미 제공한 진료를 합산해 월중 상한을 지킨다. 인원 단위는 올림하되 실물 상한을 넘지 않는다. 같은 지역의 같은 사업장 인력을 여러 서비스에 중복 배정하지 않는다.
- 각 서비스의 운영률은 합산 가용 정원을 합산 시설 정원으로 나눈 값이다. 전국 효과는 편입 지역, 식민 행정은 명시된 미편입 지역에서 산정한다. 법률의 고정 효과는 한 번만 더한다. 제도 효과는 기존 최대치에서 고정치를 뺀 뒤 운영률을 곱한다. 행정력 소모도 실제 운영 비율을 따른다. 기존 1~5단계 조항으로 새 부처의 효과를 올릴 수 없다.
- 재무부는 관청 산출량을 통해 조세·배당 징수에, 외교부는 외교 행정력 공급에, 국방부는 기존 지휘관 행정비에 영향을 준다. 관청의 실제 설비, 인력·종이·전화기 지출과 공무원 임금 5단계는 유지한다. 국채의 매입자·원리금과 조약 의무를 인사로 변경하지 않는다.
- 산업 시범판의 복지 업무는 구직자 중 한 명을 기존 민간 지출 수령 기관에 고용한다. 개시 운영비 31은 곡물 기업의 개시 자금에서 이전한다. 노령연금은 집행률과 처리 인원, 기존 1인당 지급 한도, 실제 지출 상한과 잔여 국고를 모두 적용한다. 법정 최저임금의 기준액이 없는 경우에도 임의로 화폐 금액을 만들지 않는다.

## 유지하지 않는 과거 상세안

개별 의원의 표결 AI, 상임위원회·청문회, 정기 예산 심의·셧다운, 개별 판사·법원·재판·위헌심판, 범용 법령 충돌 해결, 임의 조항·증보 생성, 동일 안건에 대한 중복 입법 판정, 부처별 공무원 수동 관리는 제외한다. 학생별 등록·출석·배정, 별도 교사 직업, 유료 직업 과정도 제외한다. 허가·검수·재시공, 무역신용·화물별 보험 등 시나리오 전용 범위는 [기존 로드맵](../../ROADMAP.md)을 따른다.

## 법률 효과 82개 대조표

기존 26개 법률군·148개 선택지·71개 증보는 유지한다. 아래는 기존 카탈로그의 제도 효과 원본 행 기준이다. 모든 행을 부처에 배정해 같은 계산기로 조회한다. **34개 행**은 실제 처리 경로에 연결했다. **48개 행**은 독립된 처리 대상이나 해당 법률에 맞는 지급·계산 근거가 없어 조회까지만 지원한다. 같은 법률과 키가 두 번 나오는 경우 두 행을 합산한다. 오흐라나의 억제 효과 두 행은 서로 상쇄된다.

| 부처 | 전체 | 실제 연결 | 미연결 |
|---|---:|---:|---:|
| 내무부 | 35 | 12 | 23 |
| 경찰부 | 9 | 5 | 4 |
| 교육부 | 9 | 4 | 5 |
| 보건부 | 11 | 4 | 7 |
| 사회복지부 | 14 | 7 | 7 |
| 노동부 | 1 | 1 | 0 |
| 식민부 | 3 | 1 | 2 |
| 합계 | 82 | 34 | 48 |

| 번호 | 부처 | 법률 ID | 효과 키 | 적용 경로 |
|---:|---|---|---|---|
| 1 | 내무부 | `law_national_guard` | `interest_group_ig_petty_bourgeoisie_pol_str_mult` | 이익집단별 정치력 |
| 2 | 내무부 | `law_national_guard` | `state_conscription_rate_add` | 법정 인구 비율 한도 |
| 3 | 내무부 | `law_national_guard` | `political_movement_radicalism_add` | 정치운동의 급진성 |
| 4 | 내무부 | `law_secret_police` | `political_movement_radicalism_add` | 정치운동의 급진성 |
| 5 | 내무부 | `law_third_section` | `political_movement_radicalism_add` | 정치운동의 급진성 |
| 6 | 내무부 | `law_okhrana` | `political_movement_radicalism_add` | 정치운동의 급진성 |
| 7 | 내무부 | `law_extraordinary_commission` | `political_movement_radicalism_add` | 정치운동의 급진성 |
| 8 | 내무부 | `law_national_guard` | `state_harvest_condition_flood_impact_mult` | 미연결 |
| 9 | 내무부 | `law_national_guard` | `state_harvest_condition_wildfire_impact_mult` | 미연결 |
| 10 | 내무부 | `law_national_guard` | `state_harvest_condition_extreme_winds_impact_mult` | 미연결 |
| 11 | 내무부 | `law_national_guard` | `state_harvest_condition_drought_impact_mult` | 미연결 |
| 12 | 내무부 | `law_national_guard` | `country_coup_resistance_add` | 미연결 |
| 13 | 내무부 | `law_secret_police` | `country_coup_resistance_add` | 미연결 |
| 14 | 내무부 | `law_third_section` | `country_coup_resistance_add` | 미연결 |
| 15 | 내무부 | `law_okhrana` | `country_coup_resistance_add` | 미연결 |
| 16 | 내무부 | `law_guaranteed_liberties` | `country_coup_resistance_add` | 미연결 |
| 17 | 내무부 | `law_extraordinary_commission` | `country_coup_resistance_add` | 미연결 |
| 18 | 내무부 | `law_secret_police` | `country_suppression_attraction_factor` | 억제 명령을 받은 운동의 지지 성향 |
| 19 | 내무부 | `law_third_section` | `country_suppression_attraction_factor` | 억제 명령을 받은 운동의 지지 성향 |
| 20 | 내무부 | `law_okhrana` | `country_suppression_attraction_factor` | 억제 명령을 받은 운동의 지지 성향 |
| 21 | 내무부 | `law_okhrana` | `country_suppression_attraction_factor` | 억제 명령을 받은 운동의 지지 성향 |
| 22 | 내무부 | `law_extraordinary_commission` | `country_suppression_attraction_factor` | 억제 명령을 받은 운동의 지지 성향 |
| 23 | 내무부 | `law_secret_police` | `country_support_separatism_resistance_mult` | 미연결 |
| 24 | 내무부 | `law_okhrana` | `country_support_separatism_resistance_mult` | 미연결 |
| 25 | 내무부 | `law_extraordinary_commission` | `country_support_separatism_resistance_mult` | 미연결 |
| 26 | 내무부 | `law_secret_police` | `country_support_separatism_strength_mult` | 미연결 |
| 27 | 내무부 | `law_okhrana` | `country_support_separatism_strength_mult` | 미연결 |
| 28 | 내무부 | `law_extraordinary_commission` | `country_support_separatism_strength_mult` | 미연결 |
| 29 | 내무부 | `law_secret_police` | `country_amenability_add` | 미연결 |
| 30 | 내무부 | `law_okhrana` | `country_amenability_add` | 미연결 |
| 31 | 내무부 | `law_extraordinary_commission` | `country_amenability_add` | 미연결 |
| 32 | 내무부 | `law_guaranteed_liberties` | `state_radicals_from_political_movements_mult` | 미연결 |
| 33 | 내무부 | `law_guaranteed_liberties` | `state_loyalists_from_political_movements_mult` | 미연결 |
| 34 | 내무부 | `law_extraordinary_commission` | `state_political_strength_from_wealth_mult` | 미연결 |
| 35 | 내무부 | `law_extraordinary_commission` | `state_mortality_wealth_mult` | 미연결 |
| 36 | 경찰부 | `law_local_police` | `interest_group_ig_landowners_pol_str_mult` | 이익집단별 정치력 |
| 37 | 경찰부 | `law_local_police` | `state_turmoil_effects_mult` | 미연결 |
| 38 | 경찰부 | `law_dedicated_police` | `state_radicals_from_political_movements_mult` | 미연결 |
| 39 | 경찰부 | `law_militarized_police` | `state_radicals_from_political_movements_mult` | 미연결 |
| 40 | 경찰부 | `law_militarized_police` | `state_radicalism_increases_violent_hostility_mult` | 차별 수준별 생활고에 따른 급진화 |
| 41 | 경찰부 | `law_militarized_police` | `state_radicalism_increases_cultural_erasure_mult` | 차별 수준별 생활고에 따른 급진화 |
| 42 | 경찰부 | `law_militarized_police` | `state_radicalism_increases_open_prejudice_mult` | 차별 수준별 생활고에 따른 급진화 |
| 43 | 경찰부 | `law_militarized_police` | `interest_group_ig_armed_forces_pol_str_mult` | 이익집단별 정치력 |
| 44 | 경찰부 | `law_militarized_police` | `state_mortality_turmoil_mult` | 미연결 |
| 45 | 교육부 | `law_religious_schools` | `state_conversion_mult` | 미연결 |
| 46 | 교육부 | `law_religious_schools` | `state_education_access_add` | 편입 지역 집계 교육 접근성 |
| 47 | 교육부 | `law_public_schools` | `state_education_access_add` | 편입 지역 집계 교육 접근성 |
| 48 | 교육부 | `law_religious_schools` | `interest_group_ig_devout_pol_str_mult` | 이익집단별 정치력 |
| 49 | 교육부 | `law_private_schools` | `state_education_access_wealth_add` | 미연결 |
| 50 | 교육부 | `law_private_schools` | `interest_group_ig_intelligentsia_pol_str_mult` | 이익집단별 정치력 |
| 51 | 교육부 | `law_public_schools` | `state_assimilation_mult` | 미연결 |
| 52 | 교육부 | `law_public_schools` | `country_education_fervor_add` | 미연결 |
| 53 | 교육부 | `law_public_schools` | `state_literacy_growth_add` | 미연결 |
| 54 | 보건부 | `law_charitable_health_system` | `state_mortality_mult` | 편입 지역 사망 위험 |
| 55 | 보건부 | `law_public_health_insurance` | `state_mortality_mult` | 편입 지역 사망 위험 |
| 56 | 보건부 | `law_charitable_health_system` | `interest_group_ig_devout_pol_str_mult` | 이익집단별 정치력 |
| 57 | 보건부 | `law_charitable_health_system` | `state_pollution_reduction_health_mult` | 미연결 |
| 58 | 보건부 | `law_private_health_insurance` | `state_pollution_reduction_health_mult` | 미연결 |
| 59 | 보건부 | `law_public_health_insurance` | `state_pollution_reduction_health_mult` | 미연결 |
| 60 | 보건부 | `law_charitable_health_system` | `state_food_security_add` | 미연결 |
| 61 | 보건부 | `law_private_health_insurance` | `interest_group_ig_petty_bourgeoisie_pol_str_mult` | 이익집단별 정치력 |
| 62 | 보건부 | `law_private_health_insurance` | `state_mortality_wealth_mult` | 미연결 |
| 63 | 보건부 | `law_private_health_insurance` | `state_upper_strata_standard_of_living_add` | 미연결 |
| 64 | 보건부 | `law_public_health_insurance` | `state_standard_of_living_add` | 미연결 |
| 65 | 사회복지부 | `law_chiefs_distribute_aid` | `interest_group_ig_landowners_pol_str_mult` | 이익집단별 정치력 |
| 66 | 사회복지부 | `law_chiefs_distribute_aid` | `interest_group_ig_devout_pol_str_mult` | 이익집단별 정치력 |
| 67 | 사회복지부 | `law_chiefs_distribute_aid` | `interest_group_ig_armed_forces_pol_str_mult` | 이익집단별 정치력 |
| 68 | 사회복지부 | `law_chiefs_distribute_aid` | `state_dependent_wage_mult` | 미연결 |
| 69 | 사회복지부 | `law_old_age_pension` | `state_dependent_wage_mult` | 미연결 |
| 70 | 사회복지부 | `law_chiefs_distribute_aid` | `state_welfare_payments_add` | 미연결 |
| 71 | 사회복지부 | `law_old_age_pension` | `state_welfare_payments_add` | 노령연금 집행 한도 |
| 72 | 사회복지부 | `law_chiefs_distribute_aid` | `country_bureaucracy_add` | 복지 행정력 공급 |
| 73 | 사회복지부 | `law_poor_laws` | `state_political_strength_from_welfare_mult` | 미연결 |
| 74 | 사회복지부 | `law_wage_subsidies` | `building_minimum_wage_mult` | 법정 최저임금이 있는 신규 계약과 채용 심사 |
| 75 | 사회복지부 | `law_old_age_pension` | `building_minimum_wage_mult` | 법정 최저임금이 있는 신규 계약과 채용 심사 |
| 76 | 사회복지부 | `law_old_age_pension` | `state_working_adult_ratio_add` | 미연결 |
| 77 | 사회복지부 | `law_old_age_pension` | `state_dependent_political_participation_add` | 미연결 |
| 78 | 사회복지부 | `law_old_age_pension` | `state_food_security_add` | 미연결 |
| 79 | 노동부 | `law_worker_protections` | `building_minimum_wage_mult` | 법정 최저임금이 있는 신규 계약과 채용 심사 |
| 80 | 식민부 | `law_internal_colonization` | `state_colony_growth_creation_factor` | 미연결 |
| 81 | 식민부 | `law_internal_colonization` | `state_assimilation_mult` | 미연결 |
| 82 | 식민부 | `law_internal_colonization` | `state_migration_pull_unincorporated_mult` | 미편입 목적지의 이주 유인 |
