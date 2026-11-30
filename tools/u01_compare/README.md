# U01 급유안 두 개 비교 CLI (C++)

같은 U01 항로·가격·제약에서 A항/B항 구매량만 다른 두 급유안을 한 번에 검산해 JSON으로 출력합니다.
웹 화면과 최적화 로직은 건드리지 않습니다. 기준 계약은
[`docs/technical/u01_web_example.md#contract`](../../docs/technical/u01_web_example.md#contract)입니다.

- 합성 예시입니다. 실선 효과, 절감액, 운영 배포를 뜻하지 않습니다.
- 단위: 질량 `t`, 금액 `USD`.
- 계약(고정값): A→B→C, 시작 잔량 20 t, 탱크 100 t, 구간 소비 30/40 t, A/B 단가 600/400 USD/t,
  A/B 공급 한도 100 t, B·C 급유 전 최소 도착 잔량 10 t, C 최종 잔량 정확히 10 t, C에서는 구매하지 않습니다.

## 빌드·실행

CMake 3.16+와 C++17 컴파일러가 필요합니다. 외부 라이브러리는 쓰지 않습니다.

```bash
cd tools/u01_compare
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
(cd build && ctest --output-on-failure)

./build/u01_compare 20,40 19,41                       # JSON을 stdout으로
./build/u01_compare 20,40 19,41 --output result.json  # 파일로 (Windows PowerShell 5.1에서는 이쪽 권장)
```

Windows의 "x64 Native Tools Command Prompt for VS 2022"에서 기본 생성기(Visual Studio)를 쓰면
구성이 여러 개라 아래처럼 `Release`를 지정합니다.

```bat
cd tools\u01_compare
cmake -S . -B build
cmake --build build --config Release
pushd build
ctest -C Release --output-on-failure
popd
build\Release\u01_compare.exe 20,40 19,41 --output result.json
```

`-G Ninja`로 구성하면 실행 파일은 `build\u01_compare.exe`입니다. PowerShell 5.1의 `>`는 출력을
다른 인코딩으로 바꾸므로 JSON을 파일로 남길 때는 `--output`을 쓰세요.

## 입력

`u01_compare <1안 A,B> <2안 A,B> [--output FILE]`

- 각 안은 `A항 구매량,B항 구매량` (t). 예: `20,40`, `19.999,40.001`.
- 수량은 `0`~`100` t, 소수 셋째 자리(0.001 t)까지. 기존 웹 검산기(`web/ocean-lab/lib/u01-procurement.ts`)와 같은 규칙입니다.
- 빈칸, 음수, `1e2`·`NaN`·`inf`, 앞자리 0(`020`), 부호(`+20`), 공백, 소수 넷째 자리 이상, 100 t 초과는
  **잘못된 입력**으로 처리하고 판정하지 않습니다.

## 출력과 판정

| 필드 | 뜻 |
|---|---|
| `status` (최상위) | `ok`: 두 안 모두 입력이 올바름 / `invalid_input`: 하나라도 잘못된 입력 |
| `plans[].status` | `pass` 통과 / `fail` 탈락 / `invalid_input` 잘못된 입력(판정 없음) |
| `arrival_before_bunkering_t` | B·C항 급유 전 도착 잔량 |
| `first_violation` | 최초 위반 항구·종류·값·기준·사유. 통과안은 `null` |
| `violations` | 모든 위반(검사 순서대로) |
| `purchase_spend_usd` | 실제 계산된 구매 지출. **탈락안도 표시** |
| `comparable_cost_usd` | 비교용 비용. **통과안만 값, 탈락안·잘못된 입력은 `null`** |
| `comparison` | 비교 가능한 안과 그중 최저 비용 안. 잘못된 입력이 있으면 `null` |

- 검사 순서는 웹 검산기 `checkU01`과 같습니다. 항구마다 공급 한도 → 탱크 용량 → 다음 항구 도착 잔량을 보고,
  마지막에 C 최종 잔량을 봅니다.
- 위반은 누적됩니다. B항에서 최소 잔량을 어기면 C항에서 잔량이 10 t로 회복돼도 탈락이 유지됩니다.
- 수량은 0.001 t 단위 정수, 금액은 0.001 USD 단위 정수로 계산합니다. 10 t / 9.999 t 경계가 부동소수 오차 없이 갈립니다.
- 위반 종류: `supply`(공급 한도 초과), `capacity`(출항 잔량이 탱크 용량 초과), `reserve`(급유 전 도착 잔량 < 10 t),
  `terminal`(C 최종 잔량 ≠ 10 t).

종료 코드: `0` 두 안 모두 입력이 올바름(통과·탈락과 무관), `2` 잘못된 입력 포함, `64` 사용법 오류, `74` 출력(`--output` 파일 또는 stdout) 쓰기 실패.

## 예시

[`examples/u01_20-40_vs_19-41.json`](examples/u01_20-40_vs_19-41.json) (`u01_compare 20,40 19,41`)

| 안 | A/B 구매 | B 도착 | C 도착 | 판정 | 최초 위반 | 구매 지출 | 비교 비용 |
|---|---|---:|---:|---|---|---:|---:|
| plan1 | 20 / 40 t | 10 t | 10 t | pass | 없음 | $28,000 | $28,000 |
| plan2 | 19 / 41 t | 9 t | 10 t | fail | B `reserve` (1 t 부족) | $27,800 | `null` |

$200 차이는 탈락안의 산술 차이이며 절감액이 아닙니다.
잘못된 입력 예시는 [`examples/invalid_input.json`](examples/invalid_input.json) (`u01_compare 20,40 -1,abc`)입니다.

## 교차 검산용 입력

[`cases/cross_check_cases.csv`](cases/cross_check_cases.csv)에 경계 사례 13개의 입력과 이 CLI의 결과를 적어 두었습니다
(U01 두 안, B·C 도착 10.001/9.999 t, A·B 출항 정확히 100 t/100.001 t, 무급유 등).
**이 표의 결과 열은 C++ 출력이지 독립 기대값이 아닙니다.** Python 검산 결과와 같은 입력으로 맞춰 볼 때 씁니다.

## 테스트

`ctest`가 다음을 확인합니다.

- `unit`: U01 두 안, 잔량 경계(10 t / 9.999 t / 10.001 t, B·C 각각), 탱크 용량 경계(A·B 출항 100 t / 100.001 t),
  잘못된 입력 16종, JSON 형태, 숫자 표기.
- `cli_*_matches_example`: CLI 출력이 `examples/`의 JSON과 바이트 단위로 같음.
- `cli_invalid_input_run`, `cli_usage_error`: 잘못된 입력·사용법 오류에서 0이 아닌 종료 코드
  (정확한 코드 2/64는 CTest가 구분하지 않으며 수동으로 확인했습니다).
- `cli_output_write_failure`: 쓸 수 없는 경로(`--output`)에서 종료 코드가 정확히 `74`인지 확인합니다.
  표준 출력 쓰기 실패(`>&-` 등 닫힌 stdout)는 CTest에 넣지 않고 수동으로 확인했습니다.
