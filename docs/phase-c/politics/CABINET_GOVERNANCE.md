# VIC2.5 정치와 내각

이 문서는 현재 플레이 범위와 과거 정치 설계의 차이를 기록한다. 선거와 법률은 기존 P1~P5 원장에서 처리하고, 새 캠페인은 행정수반과 각료를 이 원장에 연결한다. 과거 설계 문서에 남은 세부 절차를 기본 구현 범위로 해석하지 않는다.

## 게임에서 확인하기

- **A 산업·가계·재정**에서 **정치·내각**을 연다. 처음에는 내무·재무·외교·국방 네 부처가 있다. 노령연금은 내무부 소관이다. **미설치 부처와 설립 조건 보기**를 켜면 담당 부처, 연구와 현행법, 설립 가능 여부가 나온다.
- 기본 캠페인의 사회 화면에서는 [사회 정책](../../phase-i/README.md)에 따라 시민권·정교 관계·이주법 개정을 제안한다. 기존 입법 권한과 심의·발효 절차를 따른다. 수용도와 동화·개종을 직접 지시하지 않는다.
- 기본 캠페인은 실제 관청과 교육 서비스로 공공 연구가 진행된다. 개시 종이 120장 중 24장을 조사에 배정하고 건설업체가 연구와 공사를 함께 맡는 사례는 구형 상세 경제의 기록이다. 검토가 끝난 성과는 다음 달부터 사용한다.
- 충분한 연구를 마친 뒤 사회부를 독립시키거나 내무부로 통폐합한다. 명단은 실제 직책만 표시한다. 선택한 각료의 특성, 해당 직책의 누적 재임일, 담당 업무와 교체 후보의 정책·정통성 예상 변화를 비교할 수 있다.
- **A 입법 시범판**에서 이틀 후 총선 결과를 확인한다. 관리내각은 자발적 개각이나 조직 개편을 할 수 없다. 과반 연정은 신임 확인 후 다음 날 정식 내각을 구성한다. 불신임으로 실각한 총리는 재신임으로 유임할 수 없다.
- **A 교육 시범판**에서 공립학교법을 시행한다. 내무부가 겸관하는 기간에도 현지 시설과 직원이 있으면 학교 접근성이 개선된다. 실제 졸업 인원에는 정수 반올림과 월별 교육 기회가 적용된다.
- **A 공동 캠페인**에서 B의 내각을 열람할 수 있다. B의 정부는 동일한 법률·인물 자격과 실제 의석을 사용한다. 상시 조약 검토는 현직 수반을 따르며 개인 위임은 이전되지 않는다. 역사 지리 미리보기에 가상 인물을 추가하지 않는다.

터미널의 `vic25_play --panel-stdio`에서 정상 개시 산업 시범판의 사회부 설립과 통폐합을 확인하는 예시다. 실제 가능일은 진행 상황에 따라 달라진다.

```text
new ECONOMY-A
step 62
form-ministry welfare
step 1
merge-ministry welfare
step 1
minister finance A-C11
step 1
```

## 설립과 업무 이관

| 독립 부처 | 기본 담당 | 현행 국가법 | 사회 연구 |
|---|---|---|---|
| 경찰 | 내무 | 경찰제도 시행 | 근대 경찰행정 |
| 교육 | 내무 | 교육제도 시행 | 교육행정 |
| 보건 | 내무 | 의료제도 시행 | 공중보건 |
| 노동 | 내무 | 규제기관 또는 노동자 보호 | 노동행정 |
| 사회 | 내무 | 임금보조 또는 노령연금 | 사회보험 |
| 식민 | 외교 | 식민정책 시행 | 식민행정 |

법이 없으면 업무와 비용이 없다. 구빈법은 내무부가 담당하고 전통적 구호는 기존 주체가 담당한다. 사회보험 연구에는 근대 행정·통계학·노동행정이 필요하다. 민간 연구만으로 정부가 설립 권한을 얻지 않는다. 국가 보유 지식 또는 국가가 발주하고 검증·지급한 연구가 실제 사용 가능해야 한다. 법률과 연구는 설립 자격만 부여한다.

정부는 9단계에 설립·통폐합을 제청한다. 다음 0단계에는 정부·법률·연구 변경을 반영하고 법적 근거가 사라진 부처를 먼저 정리한다. 이어서 자발적 개편, 인사, 결원 보충을 처리한다. 공석과 통폐합은 기존 법정 서비스와 인물 경력, 확정된 채무를 지우지 않는다. 개편 시 기관·인력·화폐를 복제하지 않는다. AI는 30일마다 실제 대상 인구, 선임 가능한 전문가와 연정 갈등을 보고 조직 개편을 판단한다.

안정적인 업무 ID와 부처명·정식 직함·약칭을 분리한다. 국가·연도·통치체제가 일치하는 고유 명칭이 우선한다. 한국과 일본의 일부 관제, 평의회와 기업 통치 양식을 우선 지원한다. 나머지는 기본 명칭을 사용한다. 구한국 명칭은 연도 단위로 구분한다. [외무아문과 외부의 명칭 변화](https://encykorea.aks.ac.kr/Article/E0039241)와 [외교부장관·외무대신의 표기 사례](https://www.mofa.go.kr/www/brd/m_4080/view.do?page=127&pitem=50&seq=371152)를 참고했다.

## 권한과 일간 처리

| 영역 | 현재 규칙 |
|---|---|
| 행정부 | 군주 친정과 대통령제는 겸직한다. 신임형 군주제, 의원내각제, 사회군주제와 평의회는 수반을 분리한다. 신정·족장·기업·식민 통치는 별도 임명직을 명시할 수 있다. 겸직 시 구형 정부 필드도 같은 인물 ID를 가리킨다. |
| 입법부 | 무의회·단원·양원과 기존 의결 정족수를 유지한다. 양원제의 상원 표결, 국가원수의 거부권과 재의결, 불신임 및 선출 의회의 공공사업 지출 한도 승인은 기존 절차를 따른다. |
| 사법부 | 법률이 정한 행정부 종속·제한적 독립·독립을 계약, 임금채권 등 기존 집행 경로에 반영한다. 자료가 없으면 미지정으로 표시한다. |
| 선거 | 총선, 상원, 국가원수, 지방의회와 지방 수반은 각각의 일정·임기·중임 제한을 사용한다. 다수대표와 비례대표, 조기해산, 실제 유권자의 참여·득표·의석 산식을 유지한다. 지방 수반 선거에도 해당 지역 주민만 참여한다. |
| 정당 | 이익집단의 여러 정당에 대한 지지와 공식 소속을 구분한다. 법적 일당제와 선거 이력에서 관찰한 일당우위·양당·다당 구도를 구분한다. |
| 내각 | 9단계에서 인사 권한, 신임, 해산·정부 개편 금지, 중복 보직을 확인한다. 다음 날 0단계에서 정부·법률 변경을 반영한 뒤 다시 확인한다. 수반 또는 정부가 바뀌어 명령이 유효하지 않으면 취소한다. |

공석은 주민 근거가 있는 실제 성인 후보로만 채운다. 기본 캠페인의 공무원 POP이 여러 문화와 종교로 나뉘어도 각 인물은 실제 주민 한 명에 연결한다. 단순한 POP 분할·합병을 사망이나 새 인물의 등용으로 처리하지 않는다. 시범판의 개시 후보는 최대 12명이다. 망명·비활성·주민 근거 소멸은 결원 사유다. 집계 인구 감소로 실제 자리가 모자랄 때만 인물 ID 순으로 부족분을 정리한다.

## 개인 특성과 공공 서비스

- 개시 전문 분야와 인물별 특성을 사용한다. 365일 누적 재임하면 해당 분야 전문성, 1,095일에는 행정가 특성을 얻는다. 실제 협상이 성립한 정치 사건에서 수반이 협상가 특성을 얻고 불신임으로 실각하면 잃는다. 실재 인물 근거가 없는 수반에게 경력을 생성하지 않는다.
- 업무별 담당자 한 사람의 관련 특성만 적용한다. 교육자는 교육 접근성을 최대 2.5%p, 공중보건 전문가는 사망률 보정을 최대 −1%p 조정한다. 재정 전문가·외교가·조직가는 각각 관청 산출·외교 공급·지휘 행정비에 영향을 준다. 공석이나 무관한 특성은 기본 법률 효과를 유지한다.
- 연정의 각료 대표성 부족과 시행 중인 법률 분야별 인물 간 이견은 각각 최대 5점까지 정통성을 낮춘다. 협상가 수반은 이견 감점을 1점까지 완화한다. 이익집단의 기존 이념·정치력 효과와 개인 특성은 별도로 처리한다.
- 법률의 고정 효과와 각 서비스의 기본 효과를 한 번씩 적용한다. 서비스 도달률은 지역별 대상자와 가용 정원 중 작은 수를 대상자 수로 나눈다. 자격은 학령·학력, 퇴직·고용 상태, 편입 여부 등 해당 업무에 맞춘다. 전국 단위 효과에는 실제 대상 인구 가중치를 적용한다.
- 실제 현지 직원과 비파업 인원, 운영자·국고 자금, 체불, 접근성과 물자가 공급을 제한한다. 병원은 월중 기제공 진료와 보유 의약품을 반영한다. 노령연금은 처리 가능한 인원·법정 상한·실제 지출 한도·남은 국고를 지킨다.
- 행정 업무량은 시행법별 대상 10만 명당 기본 10을 사용한다. 법률과 행정 관련 특성만 비용을 바꾼다. 능숙한 행정가는 담당 비용 −10%, 부패함은 +10%다. 정원·공석·부처 수로 업무량을 곱하지 않는다. 국고와 행정역량은 전국 통합이고 공무원 임금 단계와 실제 관청 투입은 유지한다.

기존 내각 저장 블록은 그대로 두고 `VIC25_PHASEC_DEPARTMENTS_1`에 독립 조직, 대기 명령, 인물 특성과 재임 기록을 저장한다. 연구는 D 원장에서 다시 조회한다. 이전 내각 저장은 상설 부처와 인물 근거를 보존하고 연구 증빙이 없는 독립 직위와 대기 명령은 정리한다. 내각 확장이 없는 구형 저장은 기존 경로를 유지한다.

## 유지하지 않는 과거 상세안

개별 의원의 표결 AI, 상임위원회·청문회, 정기 예산 심의·셧다운, 개별 판사·법원·재판·위헌심판, 범용 법령 충돌 해결, 임의 조항·증보 생성, 동일 안건에 대한 중복 입법 판정, 부처별 공무원 수동 관리는 제외한다. 학생별 등록·출석·배정, 별도 교사 직업, 유료 직업 과정도 제외한다. 허가·검수·재시공, 무역신용·화물별 보험 등 시나리오 전용 범위는 [기존 로드맵](../../ROADMAP.md)을 따른다.

## 법률 효과 82개 대조표

기존 26개 법률군·148개 선택지·71개 증보를 유지한다. 아래는 카탈로그의 제도 효과 원본 행 기준이다. 같은 법률과 키가 두 번 나오는 경우 두 행을 합산한다. 오흐라나의 억제 효과 두 행은 서로 상쇄된다.

### 기본 사회 정책의 추가 연결 기준

| 번호 | 관련 업무 | 지역별 인수 조건 |
|---:|---|---|
| 45행 | 종교학교 | 정교 관계법이 개종을 허용한 지역의 대상 인구에 `state_conversion_mult`를 현지 교육 서비스 도달률에 비례해 적용한다. |
| 51행 | 공립학교 | 해당 문화의 본토 밖에서 동화가 허용된 인구에 `state_assimilation_mult`를 현지 교육 서비스 도달률에 비례해 적용한다. |

두 효과는 [지역별 교육 공급](../../phase-i/I-E1_EDUCATION_SERVICES_ATTAINMENT.md)과 [월말 전이](../../phase-i/I-C1_CULTURE_LANGUAGE_RELIGION.md#월말-동화와-개종)를 거쳐 각각 한 번만 적용한다. 교육부를 분리하기 전에는 내무부 소관이다. 담당자가 없거나 관련 특성이 없어도 법률의 기본 효과와 실제 서비스는 유지한다. 별도의 부처별 예산이나 5단계 투자로 증폭하지 않는다. 49·53·62·76행은 후속 검토 대상으로 둔다.

### 이전 연결 현황과 행별 적용 범위

아래 개수는 사회 정책 변경 전 기록이다. 당시 실제 처리 경로 34개와 조회 전용 48개를 기준으로 삼는다. 45·51행의 추가 연결은 위 인수 조건을 충족한 뒤 검증 결과에 따라 집계한다.

| 부처 | 전체 | 종전 연결 | 종전 미연결 |
|---|---:|---:|---:|
| 내무부 | 35 | 12 | 23 |
| 경찰부 | 9 | 5 | 4 |
| 교육부 | 9 | 4 | 5 |
| 보건부 | 11 | 4 | 7 |
| 사회부 | 14 | 7 | 7 |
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
| 45 | 교육부 | `law_religious_schools` | `state_conversion_mult` | 기본 사회 정책의 지역별 개종 보정 대상 |
| 46 | 교육부 | `law_religious_schools` | `state_education_access_add` | 편입 지역 집계 교육 접근성 |
| 47 | 교육부 | `law_public_schools` | `state_education_access_add` | 편입 지역 집계 교육 접근성 |
| 48 | 교육부 | `law_religious_schools` | `interest_group_ig_devout_pol_str_mult` | 이익집단별 정치력 |
| 49 | 교육부 | `law_private_schools` | `state_education_access_wealth_add` | 미연결 · 후속 검토 |
| 50 | 교육부 | `law_private_schools` | `interest_group_ig_intelligentsia_pol_str_mult` | 이익집단별 정치력 |
| 51 | 교육부 | `law_public_schools` | `state_assimilation_mult` | 기본 사회 정책의 지역별 동화 보정 대상 |
| 52 | 교육부 | `law_public_schools` | `country_education_fervor_add` | 미연결 |
| 53 | 교육부 | `law_public_schools` | `state_literacy_growth_add` | 미연결 · 후속 검토 |
| 54 | 보건부 | `law_charitable_health_system` | `state_mortality_mult` | 편입 지역 사망 위험 |
| 55 | 보건부 | `law_public_health_insurance` | `state_mortality_mult` | 편입 지역 사망 위험 |
| 56 | 보건부 | `law_charitable_health_system` | `interest_group_ig_devout_pol_str_mult` | 이익집단별 정치력 |
| 57 | 보건부 | `law_charitable_health_system` | `state_pollution_reduction_health_mult` | 미연결 |
| 58 | 보건부 | `law_private_health_insurance` | `state_pollution_reduction_health_mult` | 미연결 |
| 59 | 보건부 | `law_public_health_insurance` | `state_pollution_reduction_health_mult` | 미연결 |
| 60 | 보건부 | `law_charitable_health_system` | `state_food_security_add` | 미연결 |
| 61 | 보건부 | `law_private_health_insurance` | `interest_group_ig_petty_bourgeoisie_pol_str_mult` | 이익집단별 정치력 |
| 62 | 보건부 | `law_private_health_insurance` | `state_mortality_wealth_mult` | 미연결 · 후속 검토 |
| 63 | 보건부 | `law_private_health_insurance` | `state_upper_strata_standard_of_living_add` | 미연결 |
| 64 | 보건부 | `law_public_health_insurance` | `state_standard_of_living_add` | 미연결 |
| 65 | 사회부 | `law_chiefs_distribute_aid` | `interest_group_ig_landowners_pol_str_mult` | 이익집단별 정치력 |
| 66 | 사회부 | `law_chiefs_distribute_aid` | `interest_group_ig_devout_pol_str_mult` | 이익집단별 정치력 |
| 67 | 사회부 | `law_chiefs_distribute_aid` | `interest_group_ig_armed_forces_pol_str_mult` | 이익집단별 정치력 |
| 68 | 사회부 | `law_chiefs_distribute_aid` | `state_dependent_wage_mult` | 미연결 |
| 69 | 사회부 | `law_old_age_pension` | `state_dependent_wage_mult` | 미연결 |
| 70 | 사회부 | `law_chiefs_distribute_aid` | `state_welfare_payments_add` | 미연결 |
| 71 | 사회부 | `law_old_age_pension` | `state_welfare_payments_add` | 노령연금 집행 한도 |
| 72 | 사회부 | `law_chiefs_distribute_aid` | `country_bureaucracy_add` | 복지 행정력 공급 |
| 73 | 사회부 | `law_poor_laws` | `state_political_strength_from_welfare_mult` | 미연결 |
| 74 | 사회부 | `law_wage_subsidies` | `building_minimum_wage_mult` | 법정 최저임금이 있는 신규 계약과 채용 심사 |
| 75 | 사회부 | `law_old_age_pension` | `building_minimum_wage_mult` | 법정 최저임금이 있는 신규 계약과 채용 심사 |
| 76 | 사회부 | `law_old_age_pension` | `state_working_adult_ratio_add` | 미연결 · 후속 검토 |
| 77 | 사회부 | `law_old_age_pension` | `state_dependent_political_participation_add` | 미연결 |
| 78 | 사회부 | `law_old_age_pension` | `state_food_security_add` | 미연결 |
| 79 | 노동부 | `law_worker_protections` | `building_minimum_wage_mult` | 법정 최저임금이 있는 신규 계약과 채용 심사 |
| 80 | 식민부 | `law_internal_colonization` | `state_colony_growth_creation_factor` | 미연결 |
| 81 | 식민부 | `law_internal_colonization` | `state_assimilation_mult` | 미연결 |
| 82 | 식민부 | `law_internal_colonization` | `state_migration_pull_unincorporated_mult` | 미편입 목적지의 이주 유인 |
