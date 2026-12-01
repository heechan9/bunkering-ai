// U01 two-plan checker (synthetic A -> B -> C, tonnes / USD).
//
// Mirrors web/ocean-lab/lib/u01-procurement.ts `checkU01`, but compares two plans
// at once. Quantities are held as integer milli-tonnes and costs as integer
// milli-USD, so reserve boundaries such as 10 t vs 9.999 t are decided exactly.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace u01 {

using Milli = std::int64_t;  // 1/1000 of a tonne, or 1/1000 of a USD

// Fixed U01 contract (docs/technical/u01_web_example.md#contract).
struct Contract {
    std::array<const char*, 3> ports{"A", "B", "C"};
    Milli initial = 20'000;                    // A arrival inventory, mt
    Milli capacity = 100'000;                  // tank capacity, mt
    std::array<Milli, 2> consumption{30'000, 40'000};  // A->B, B->C, mt
    std::array<std::int64_t, 2> price_usd_per_t{600, 400};  // A, B
    std::array<Milli, 2> supply{100'000, 100'000};     // A, B
    std::array<Milli, 2> reserve{10'000, 10'000};      // arrival at B, C
    Milli terminal = 10'000;                   // C arrival must equal this
    int input_decimals = 3;                    // 0.001 t input precision
};

const Contract& contract();

enum class InputErrorCode { Empty, Negative, Format, TooManyDecimals, OutOfRange, PlanFormat };
const char* to_string(InputErrorCode code);

struct InputError {
    std::string field;  // "A", "B" or "plan"
    InputErrorCode code;
    std::string message;
};

struct ParsedQuantity {
    std::optional<Milli> value;
    std::optional<InputError> error;
};

// Accepts only ^(0|[1-9][0-9]*)(\.[0-9]{1,3})?$ within 0..capacity t.
ParsedQuantity parse_quantity(const std::string& text, const std::string& field);

enum class ViolationKind { Supply, Capacity, Reserve, Terminal };
const char* to_string(ViolationKind kind);

struct Violation {
    std::string port;
    ViolationKind kind;
    Milli value;   // offending tonnes (mt)
    Milli limit;   // limit tonnes (mt)
    std::string message;
};

struct LedgerRow {
    std::string port;
    Milli arrival;       // before bunkering
    Milli purchase;
    Milli departure;
    Milli consumption;
    std::string next_port;
    Milli next_arrival;  // before bunkering at next port
    Milli cost;          // milli-USD
};

enum class PlanStatus { Pass, Fail, InvalidInput };
const char* to_string(PlanStatus status);

struct PlanResult {
    std::string label;
    std::string raw_input;
    PlanStatus status = PlanStatus::InvalidInput;
    std::vector<InputError> input_errors;
    std::array<Milli, 2> purchase{0, 0};
    std::vector<LedgerRow> ledger;
    std::vector<Violation> violations;   // in check order; [0] is the first violation
    Milli spend = 0;                     // milli-USD, actual purchase outlay
    bool valid_input() const { return status != PlanStatus::InvalidInput; }
    std::optional<Milli> comparable_cost() const {
        return status == PlanStatus::Pass ? std::optional<Milli>(spend) : std::nullopt;
    }
};

// Plan text is "A,B" in tonnes, e.g. "20,40" or "19.999,40.001".
PlanResult check_plan(const std::string& label, const std::string& plan_text);
PlanResult check_quantities(const std::string& label, Milli a, Milli b);

// Fixed-point milli value -> shortest decimal text ("9.999", "28000", "-10", "0.4").
std::string format_milli(Milli value);

std::string to_json(const std::vector<PlanResult>& plans);

}  // namespace u01
