// Unit tests for the U01 two-plan checker. No external framework: any failed
// CHECK prints its location and the process exits non-zero (CTest reports it).
#include <iostream>
#include <string>

#include "u01_compare.hpp"

using namespace u01;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                                   \
    do {                                                                              \
        ++checks;                                                                     \
        if (!(cond)) {                                                                \
            ++failures;                                                               \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #cond "\n"; \
        }                                                                             \
    } while (0)

static Milli b_arrival(const PlanResult& r) { return r.ledger.at(0).next_arrival; }
static Milli c_arrival(const PlanResult& r) { return r.ledger.at(1).next_arrival; }

static void u01_pass_20_40() {
    PlanResult r = check_plan("plan1", "20,40");
    CHECK(r.status == PlanStatus::Pass);
    CHECK(b_arrival(r) == 10'000);
    CHECK(c_arrival(r) == 10'000);
    CHECK(r.spend == 28'000'000);  // $28,000
    CHECK(r.comparable_cost().has_value() && *r.comparable_cost() == 28'000'000);
    CHECK(r.violations.empty());
}

static void u01_fail_19_41_at_b_even_though_c_recovers() {
    PlanResult r = check_plan("plan2", "19,41");
    CHECK(r.status == PlanStatus::Fail);
    CHECK(b_arrival(r) == 9'000);
    CHECK(c_arrival(r) == 10'000);         // C recovers to 10 t ...
    CHECK(r.spend == 27'800'000);          // actual outlay still shown: $27,800
    CHECK(!r.comparable_cost().has_value());  // ... but no comparable cost
    CHECK(r.violations.size() == 1);       // only B; C itself is fine
    CHECK(r.violations.at(0).port == "B");
    CHECK(r.violations.at(0).kind == ViolationKind::Reserve);
    CHECK(r.violations.at(0).value == 9'000 && r.violations.at(0).limit == 10'000);
}

static void reserve_boundary_exact_10_and_9_999() {
    PlanResult low = check_plan("p", "19.999,40.001");
    CHECK(low.status == PlanStatus::Fail);
    CHECK(b_arrival(low) == 9'999);
    CHECK(c_arrival(low) == 10'000);
    CHECK(low.violations.size() == 1 && low.violations[0].port == "B");
    CHECK(low.spend == 19'999 * 600 + 40'001 * 400);  // $27,999.8

    PlanResult high = check_plan("p", "20.001,39.999");
    CHECK(high.status == PlanStatus::Pass);
    CHECK(b_arrival(high) == 10'001);
    CHECK(high.spend == 28'000'200);  // $28,000.2

    PlanResult c_low = check_plan("p", "20,39.999");
    CHECK(c_low.status == PlanStatus::Fail);
    CHECK(c_arrival(c_low) == 9'999);
    CHECK(c_low.violations.size() == 2);
    CHECK(c_low.violations[0].port == "C" && c_low.violations[0].kind == ViolationKind::Reserve);
    CHECK(c_low.violations[1].kind == ViolationKind::Terminal);
}

static void tank_capacity() {
    PlanResult full_a = check_plan("p", "80,0");  // departs A with exactly 100 t
    for (const auto& v : full_a.violations) CHECK(v.kind != ViolationKind::Capacity);
    CHECK(full_a.violations.at(0).kind == ViolationKind::Terminal);  // C arrives with 30 t

    PlanResult over_a = check_plan("p", "80.001,0");
    CHECK(over_a.status == PlanStatus::Fail);
    CHECK(over_a.violations.at(0).port == "A");
    CHECK(over_a.violations.at(0).kind == ViolationKind::Capacity);
    CHECK(over_a.violations.at(0).value == 100'001);

    PlanResult full_b = check_plan("p", "20,90");  // B arrival 10, departs with 100 t
    for (const auto& v : full_b.violations) CHECK(v.kind != ViolationKind::Capacity);

    PlanResult over_b = check_plan("p", "20,90.001");
    CHECK(over_b.status == PlanStatus::Fail);
    CHECK(over_b.violations.at(0).port == "B");
    CHECK(over_b.violations.at(0).kind == ViolationKind::Capacity);
    CHECK(over_b.ledger.at(1).departure == 100'001);
    CHECK(over_b.spend == 20'000 * 600 + 90'001 * 400);  // failed plan keeps its outlay
    CHECK(!over_b.comparable_cost().has_value());
}

static void invalid_inputs_are_not_verdicts() {
    struct Case { const char* text; const char* field; InputErrorCode code; };
    const Case cases[] = {
        {",40", "A", InputErrorCode::Empty},
        {"-1,40", "A", InputErrorCode::Negative},
        {"20,abc", "B", InputErrorCode::Format},
        {"20,1e2", "B", InputErrorCode::Format},
        {"20,NaN", "B", InputErrorCode::Format},
        {"20,inf", "B", InputErrorCode::Format},
        {"020,40", "A", InputErrorCode::Format},
        {"+20,40", "A", InputErrorCode::Format},
        {" 20,40", "A", InputErrorCode::Format},
        {"20.,40", "A", InputErrorCode::Format},
        {".5,40", "A", InputErrorCode::Format},
        {"20.0001,40", "A", InputErrorCode::TooManyDecimals},
        {"100.001,0", "A", InputErrorCode::OutOfRange},
        {"9999999999999999999999,0", "A", InputErrorCode::OutOfRange},
        {"20", "plan", InputErrorCode::PlanFormat},
        {"20,40,1", "plan", InputErrorCode::PlanFormat},
    };
    for (const Case& c : cases) {
        PlanResult r = check_plan("p", c.text);
        CHECK(r.status == PlanStatus::InvalidInput);
        CHECK(!r.valid_input());
        CHECK(r.ledger.empty() && r.violations.empty());
        CHECK(!r.comparable_cost().has_value());
        CHECK(!r.input_errors.empty());
        if (!r.input_errors.empty()) {
            CHECK(r.input_errors[0].field == c.field);
            CHECK(r.input_errors[0].code == c.code);
            if (r.input_errors[0].code != c.code) std::cerr << "  input: " << c.text << "\n";
        }
    }
    PlanResult both = check_plan("p", "-1,abc");
    CHECK(both.input_errors.size() == 2);

    CHECK(check_plan("p", "100,0").valid_input());    // capacity itself is a valid input
    CHECK(check_plan("p", "0,0").valid_input());
    CHECK(check_plan("p", "20.000,40.0").status == PlanStatus::Pass);
}

static void json_shape() {
    const std::string ok = to_json({check_plan("plan1", "20,40"), check_plan("plan2", "19,41")});
    CHECK(ok.find("\"status\": \"ok\"") != std::string::npos);
    CHECK(ok.find("\"comparable_cost_usd\": null") != std::string::npos);
    CHECK(ok.find("\"purchase_spend_usd\": 27800") != std::string::npos);
    CHECK(ok.find("\"lowest_comparable_cost_plan\": \"plan1\"") != std::string::npos);

    const std::string bad = to_json({check_plan("plan1", "20,40"), check_plan("plan2", "20,\"x")});
    CHECK(bad.find("\"status\": \"invalid_input\"") != std::string::npos);
    CHECK(bad.find("\"comparison\": null") != std::string::npos);
    CHECK(bad.find("\"20,?x\"") == std::string::npos);  // printable ASCII kept, quotes escaped
    CHECK(bad.find("\"20,\\\"x\"") != std::string::npos);

    const std::string none = to_json({check_plan("plan1", "19,41"), check_plan("plan2", "80.001,0")});
    CHECK(none.find("\"comparable_plans\": []") != std::string::npos);
    CHECK(none.find("\"lowest_comparable_cost_plan\": null") != std::string::npos);
}

static void formatting() {
    CHECK(format_milli(0) == "0");
    CHECK(format_milli(9'999) == "9.999");
    CHECK(format_milli(10'000) == "10");
    CHECK(format_milli(400) == "0.4");
    CHECK(format_milli(-10'000) == "-10");
    CHECK(format_milli(-1) == "-0.001");
    CHECK(format_milli(28'000'200) == "28000.2");
}

int main() {
    u01_pass_20_40();
    u01_fail_19_41_at_b_even_though_c_recovers();
    reserve_boundary_exact_10_and_9_999();
    tank_capacity();
    invalid_inputs_are_not_verdicts();
    json_shape();
    formatting();
    std::cout << (checks - failures) << "/" << checks << " checks passed\n";
    return failures == 0 ? 0 : 1;
}
