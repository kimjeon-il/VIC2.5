# POP-D0~D3 설계 문서 색인

> 새 기본 캠페인에는 [사회 정책](../phase-i/README.md)과 [경제 2.1](../phase-c/economy/ECONOMIC_ADRS.md)을 적용한다. 아래 D0~D3는 공통 원본과 상세 시나리오의 과거 설계 기록이다.

## 기본 캠페인의 POP

- [Phase B](../../include/vic25/phase_b_world.hpp)의 실제 인구와 고용을 주·문화·종교·공통 직업에 따라 조회한다. 직업, 직장, 실직 여부, 생활수준은 각각 구분한다. 사업장별 일자리 수를 문화·종교 수만큼 늘리지 않는다. 보유 현금과 소비 내역은 경제 2.1에서 읽는다.
- 출생은 실제 부양 인구로, 사망은 실제 인원 감소로 기록한다. 이직·이주만으로 문화나 종교가 바뀌지 않는다. 월말 동화와 개종에 [법적 대상과 잔여량](../phase-i/I-C1_CULTURE_LANGUAGE_RELIGION.md)을 적용한다. 분할·병합 시 인구와 자금, 인물과 실제 주민의 연결을 대조한다.
- `VIC25_PHASEC_AGGREGATE_4`와 기존 집계 저장 1~3의 독해 기준은 [캠페인 안내](../time/INDUSTRIAL_ECONOMY.md#구형-저장과-상세-경제)를 따른다. 저장을 열면서 새 문화 구성이나 각료를 다시 배정하지 않는다.

## D0~D3 최초 설계 당시의 기록

**작성 당시 설계 상태** · 설계 계약 버전: pop-design/1.1 · 작성: 2026-11-03

D0~D3는 당시 POP 데이터·사건·월별 연산에 적용한 설계 기준이다. 기존 docs/POP_MODEL.md, docs/ARCHITECTURE.md, docs/MONTHLY_RULES.md에는 초기 스캐폴드에 관한 역사적 기술이 남아 있으며 충돌할 경우 이 계약을 우선한다. 기존 C++20 스캐폴드는 변경하지 않았다.

| 단계 | 설계 결정 | 문서 |
|---|---|---|
| **D0** | 인구 코호트·경제 POP·가구 풀과 PopulationSlice 유일한 headcount 원본, ID/소유 책임 | [D0_ARCHITECTURE](D0_ARCHITECTURE.md) |
| **D1** | 필드형식, 복합 건강·학력, 자산과 직업 분리, 희소 인구 셀, 참조·누락 데이터 | [D1_SCHEMA](D1_SCHEMA.md) |
| **D2** | 출생·사망·이주·이직·질병·부상·징집·제대 등 원자적 이벤트, 자산/고용 동기화 | [D2_TRANSITIONS](D2_TRANSITIONS.md) |
| **D3** | 12단계 월별 실행, 롤백, 결정론, 분할·병합, 성능 프로파일링, 저장 형식 | [D3_RUNTIME](D3_RUNTIME.md) |

부속:
- [DESIGN_DECISIONS](DESIGN_DECISIONS.md): 설계결정(ADR) 및 구현 중 튜닝/보류 항목
- [MIGRATION](MIGRATION.md): 기존 1.0 Pop/CohortKey/원장과 호환·전환 계획
- [ACCEPTANCE_TESTS](ACCEPTANCE_TESTS.md): D0~D3 구현 게이트/반례/장기 검증 계획
- [6인구 기준 fixture](examples/six_people.json) · [예시 JSON Schema](examples/pop-design-1.1.schema.json): 스키마·집계·비노동인구 검수용 데이터. JSON Schema는 교차 참조/수량 보존까지 보장하지 않음

## D0~D3 작성 시점의 진행 상황

- **완료(설계):** D0/D1/D2/D3의 책임·자료형·상태 전이·계산 일정·검증 항목을 문서로 확정.
- **미완료(구현):** 실제 PopulationSlice 레지스트리, HealthProfile 분할, 이벤트 원자성/rollback, 스냅샷, 가구 엔진, 월별 경제 청산, 성능 벤치마크는 구현되지 않음.
- **현재 빌드:** 이전 커밋의 POP/금융/재고 최소 스캐폴드. 여기서 POP-D0~D3 완료라고 표시하는 것은 **설계 완료**만 의미함.

## 당시 구현 착수 순서

1. Migration facade/새 레지스트리와 6인구 fixture → D0/D1 계약 단위 테스트.
2. 원자적 PopulationEvent / 고용·보건·자산 동시전이 → D2 테스트.
3. 월간 StageWorld/Commit, 결정론적 seed와 회귀 검사 → D3 테스트.
4. 그 후 POP-I1(출생·사망·고령화)부터 기능 추가.

설계는 인구·경제·정치·군사 연결에 필요한 인터페이스를 우선 고정하며, 빅토리아 3의 원본 코드·수치·모딩 파일을 복제한 것은 아니다.
