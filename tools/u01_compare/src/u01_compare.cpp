#include "u01_compare.hpp"

#include <cstdlib>
#include <sstream>

namespace u01 {

const Contract& contract() {
    static const Contract c{};
    return c;
}

const char* to_string(InputErrorCode code) {
    switch (code) {
        case InputErrorCode::Empty: return "empty";
        case InputErrorCode::Negative: return "negative";
        case InputErrorCode::Format: return "format";
        case InputErrorCode::TooManyDecimals: return "too_many_decimals";
        case InputErrorCode::OutOfRange: return "out_of_range";
        case InputErrorCode::PlanFormat: return "plan_format";
    }
    return "unknown";
}

const char* to_string(ViolationKind kind) {
    switch (kind) {
        case ViolationKind::Supply: return "supply";
        case ViolationKind::Capacity: return "capacity";
        case ViolationKind::Reserve: return "reserve";
        case ViolationKind::Terminal: return "terminal";
    }
    return "unknown";
}

const char* to_string(PlanStatus status) {
    switch (status) {
        case PlanStatus::Pass: return "pass";
        case PlanStatus::Fail: return "fail";
        case PlanStatus::InvalidInput: return "invalid_input";
    }
    return "unknown";
}

std::string format_milli(Milli value) {
    const bool negative = value < 0;
    // Magnitudes here stay far below INT64_MAX; negate safely anyway.
    std::uint64_t mag = negative ? std::uint64_t(0) - std::uint64_t(value) : std::uint64_t(value);
    std::string out = std::to_string(mag / 1000);
    std::uint64_t frac = mag % 1000;
    if (frac != 0) {
        std::string digits = std::to_string(frac);
        digits.insert(0, 3 - digits.size(), '0');
        while (!digits.empty() && digits.back() == '0') digits.pop_back();
        out += "." + digits;
    }
    return negative ? "-" + out : out;
}

static bool is_digit(char c) { return c >= '0' && c <= '9'; }

ParsedQuantity parse_quantity(const std::string& text, const std::string& field) {
    auto fail = [&](InputErrorCode code, const std::string& why) {
        return ParsedQuantity{std::nullopt, InputError{field, code, field + "항 구매량" + why}};
    };
    if (text.empty()) return fail(InputErrorCode::Empty, "이 비어 있습니다.");
    if (text[0] == '-') return fail(InputErrorCode::Negative, "은 음수일 수 없습니다.");

    std::size_t i = 0;
    while (i < text.size() && is_digit(text[i])) ++i;
    const std::string whole = text.substr(0, i);
    std::string frac;
    if (i < text.size() && text[i] == '.') {
        std::size_t j = i + 1;
        while (j < text.size() && is_digit(text[j])) ++j;
        frac = text.substr(i + 1, j - i - 1);
        if (frac.empty()) i = text.size() + 1;  // force format error: "20."
        else i = j;
    }
    const bool shape_ok = i == text.size() && !whole.empty() && !(whole.size() > 1 && whole[0] == '0');
    if (!shape_ok) return fail(InputErrorCode::Format, "은 0~100 t 사이의 숫자(예: 20, 19.999)여야 합니다.");
    if (static_cast<int>(frac.size()) > contract().input_decimals)
        return fail(InputErrorCode::TooManyDecimals, "은 소수 셋째 자리(0.001 t)까지만 입력할 수 있습니다.");
    if (whole.size() > 6) return fail(InputErrorCode::OutOfRange, "이 탱크 용량 100 t를 넘습니다.");

    Milli value = std::strtoll(whole.c_str(), nullptr, 10) * 1000;
    std::string padded = frac;
    padded.append(3 - padded.size(), '0');
    value += std::strtoll(padded.c_str(), nullptr, 10);
    if (value > contract().capacity) return fail(InputErrorCode::OutOfRange, "이 탱크 용량 100 t를 넘습니다.");
    return ParsedQuantity{value, std::nullopt};
}

PlanResult check_quantities(const std::string& label, Milli a, Milli b) {
    const Contract& c = contract();
    PlanResult r;
    r.label = label;
    r.purchase = {a, b};
    Milli inventory = c.initial;
    for (int i = 0; i < 2; ++i) {
        const std::string port = c.ports[i];
        const std::string next = c.ports[i + 1];
        LedgerRow row{port, inventory, r.purchase[i], inventory + r.purchase[i], c.consumption[i], next, 0, 0};
        row.next_arrival = row.departure - row.consumption;
        row.cost = row.purchase * c.price_usd_per_t[i];  // mt * USD/t = milli-USD

        // Same order as checkU01: supply, capacity at this port, then the next arrival.
        // Violations accumulate; a later refill never clears an earlier failure.
        if (row.purchase > c.supply[i])
            r.violations.push_back({port, ViolationKind::Supply, row.purchase, c.supply[i],
                                    port + "항 구매량 " + format_milli(row.purchase) + " t가 공급 한도 " +
                                        format_milli(c.supply[i]) + " t를 넘습니다."});
        if (row.departure > c.capacity)
            r.violations.push_back({port, ViolationKind::Capacity, row.departure, c.capacity,
                                    port + "항 출항 잔량 " + format_milli(row.departure) + " t가 탱크 용량 " +
                                        format_milli(c.capacity) + " t를 " +
                                        format_milli(row.departure - c.capacity) + " t 넘습니다."});
        if (row.next_arrival < c.reserve[i])
            r.violations.push_back({next, ViolationKind::Reserve, row.next_arrival, c.reserve[i],
                                    next + "항 급유 전 도착 잔량 " + format_milli(row.next_arrival) +
                                        " t가 최소 " + format_milli(c.reserve[i]) + " t보다 " +
                                        format_milli(c.reserve[i] - row.next_arrival) + " t 부족합니다."});
        r.ledger.push_back(row);
        r.spend += row.cost;
        inventory = row.next_arrival;
    }
    if (inventory != c.terminal)
        r.violations.push_back({c.ports[2], ViolationKind::Terminal, inventory, c.terminal,
                                std::string(c.ports[2]) + "항 최종 잔량 " + format_milli(inventory) +
                                    " t가 목표 " + format_milli(c.terminal) + " t와 다릅니다."});
    r.status = r.violations.empty() ? PlanStatus::Pass : PlanStatus::Fail;
    return r;
}

PlanResult check_plan(const std::string& label, const std::string& plan_text) {
    PlanResult invalid;
    invalid.label = label;
    invalid.raw_input = plan_text;
    invalid.status = PlanStatus::InvalidInput;

    const std::size_t comma = plan_text.find(',');
    if (comma == std::string::npos || plan_text.find(',', comma + 1) != std::string::npos) {
        invalid.input_errors.push_back({"plan", InputErrorCode::PlanFormat,
                                        "급유안은 'A항,B항' 형식의 구매량 두 개여야 합니다 (예: 20,40)."});
        return invalid;
    }
    ParsedQuantity a = parse_quantity(plan_text.substr(0, comma), "A");
    ParsedQuantity b = parse_quantity(plan_text.substr(comma + 1), "B");
    if (a.error) invalid.input_errors.push_back(*a.error);
    if (b.error) invalid.input_errors.push_back(*b.error);
    if (!invalid.input_errors.empty()) return invalid;

    PlanResult r = check_quantities(label, *a.value, *b.value);
    r.raw_input = plan_text;
    return r;
}

// ---------------------------------------------------------------- JSON output

static std::string json_string(const std::string& s) {
    std::string out = "\"";
    for (unsigned char ch : s) {
        switch (ch) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (ch < 0x20) {
                    static const char* hex = "0123456789abcdef";
                    out += "\\u00";
                    out += hex[ch >> 4];
                    out += hex[ch & 0xF];
                } else {
                    out += static_cast<char>(ch);
                }
        }
    }
    return out + "\"";
}

// Echoed user input: keep printable ASCII, replace anything else so output stays valid UTF-8.
static std::string json_raw_input(const std::string& s) {
    std::string clean;
    for (unsigned char ch : s) clean += (ch >= 0x20 && ch < 0x7F) ? static_cast<char>(ch) : '?';
    return json_string(clean);
}

static std::string num(Milli v) { return format_milli(v); }

static void write_plan(std::ostringstream& o, const PlanResult& p, const char* ind) {
    const Contract& c = contract();
    const std::string in = std::string(ind) + "  ";
    o << ind << "{\n";
    o << in << "\"label\": " << json_string(p.label) << ",\n";
    o << in << "\"input\": " << json_raw_input(p.raw_input) << ",\n";
    o << in << "\"status\": \"" << to_string(p.status) << "\",\n";
    o << in << "\"valid_input\": " << (p.valid_input() ? "true" : "false") << ",\n";
    if (!p.valid_input()) {
        o << in << "\"input_errors\": [\n";
        for (std::size_t i = 0; i < p.input_errors.size(); ++i) {
            const InputError& e = p.input_errors[i];
            o << in << "  {\"field\": " << json_string(e.field) << ", \"code\": \"" << to_string(e.code)
              << "\", \"message\": " << json_string(e.message) << "}" << (i + 1 < p.input_errors.size() ? "," : "")
              << "\n";
        }
        o << in << "],\n";
        o << in << "\"purchase_t\": null,\n";
        o << in << "\"arrival_before_bunkering_t\": null,\n";
        o << in << "\"first_violation\": null,\n";
        o << in << "\"violations\": [],\n";
        o << in << "\"ledger\": [],\n";
        o << in << "\"purchase_spend_usd\": null,\n";
        o << in << "\"comparable_cost_usd\": null\n";
        o << ind << "}";
        return;
    }
    o << in << "\"input_errors\": [],\n";
    o << in << "\"purchase_t\": {\"A\": " << num(p.purchase[0]) << ", \"B\": " << num(p.purchase[1]) << "},\n";
    o << in << "\"arrival_before_bunkering_t\": {\"" << c.ports[1] << "\": " << num(p.ledger[0].next_arrival)
      << ", \"" << c.ports[2] << "\": " << num(p.ledger[1].next_arrival) << "},\n";
    auto violation = [&](const Violation& v) {
        std::ostringstream s;
        s << "{\"port\": " << json_string(v.port) << ", \"kind\": \"" << to_string(v.kind)
          << "\", \"value_t\": " << num(v.value) << ", \"limit_t\": " << num(v.limit)
          << ", \"message\": " << json_string(v.message) << "}";
        return s.str();
    };
    o << in << "\"first_violation\": " << (p.violations.empty() ? "null" : violation(p.violations[0])) << ",\n";
    o << in << "\"violations\": [";
    for (std::size_t i = 0; i < p.violations.size(); ++i)
        o << (i ? ",\n" : "\n") << in << "  " << violation(p.violations[i]);
    o << (p.violations.empty() ? "" : "\n" + in) << "],\n";
    o << in << "\"ledger\": [\n";
    for (std::size_t i = 0; i < p.ledger.size(); ++i) {
        const LedgerRow& r = p.ledger[i];
        o << in << "  {\"port\": " << json_string(r.port) << ", \"arrival_t\": " << num(r.arrival)
          << ", \"purchase_t\": " << num(r.purchase) << ", \"departure_t\": " << num(r.departure)
          << ", \"consumption_t\": " << num(r.consumption) << ", \"next_port\": " << json_string(r.next_port)
          << ", \"next_arrival_t\": " << num(r.next_arrival) << ", \"cost_usd\": " << num(r.cost) << "}"
          << (i + 1 < p.ledger.size() ? "," : "") << "\n";
    }
    o << in << "],\n";
    o << in << "\"purchase_spend_usd\": " << num(p.spend) << ",\n";
    const auto cc = p.comparable_cost();
    o << in << "\"comparable_cost_usd\": " << (cc ? num(*cc) : "null") << "\n";
    o << ind << "}";
}

std::string to_json(const std::vector<PlanResult>& plans) {
    const Contract& c = contract();
    bool all_valid = true;
    for (const auto& p : plans) all_valid = all_valid && p.valid_input();

    std::ostringstream o;
    o << "{\n";
    o << "  \"schema\": \"u01-plan-compare-v1\",\n";
    o << "  \"case_id\": \"U01\",\n";
    o << "  \"data_kind\": \"synthetic\",\n";
    o << "  \"units\": {\"mass\": \"t\", \"currency\": \"USD\"},\n";
    o << "  \"contract\": {\"route\": [\"A\", \"B\", \"C\"], \"purchase_ports\": [\"A\", \"B\"], \"initial_t\": "
      << num(c.initial) << ", \"capacity_t\": " << num(c.capacity) << ", \"consumption_t\": {\"A-B\": "
      << num(c.consumption[0]) << ", \"B-C\": " << num(c.consumption[1]) << "}, \"price_usd_per_t\": {\"A\": "
      << c.price_usd_per_t[0] << ", \"B\": " << c.price_usd_per_t[1] << "}, \"supply_t\": {\"A\": "
      << num(c.supply[0]) << ", \"B\": " << num(c.supply[1]) << "}, \"min_arrival_before_bunkering_t\": {\"B\": "
      << num(c.reserve[0]) << ", \"C\": " << num(c.reserve[1]) << "}, \"terminal_t\": " << num(c.terminal)
      << ", \"input_precision_t\": 0.001},\n";
    o << "  \"status\": \"" << (all_valid ? "ok" : "invalid_input") << "\",\n";
    o << "  \"plans\": [\n";
    for (std::size_t i = 0; i < plans.size(); ++i) {
        write_plan(o, plans[i], "    ");
        o << (i + 1 < plans.size() ? ",\n" : "\n");
    }
    o << "  ],\n";
    if (!all_valid) {
        o << "  \"comparison\": null\n";
    } else {
        std::vector<const PlanResult*> ok;
        for (const auto& p : plans)
            if (p.status == PlanStatus::Pass) ok.push_back(&p);
        const PlanResult* best = nullptr;
        bool tie = false;
        for (const PlanResult* p : ok) {
            if (!best || p->spend < best->spend) { best = p; tie = false; }
            else if (p->spend == best->spend) tie = true;
        }
        o << "  \"comparison\": {\"comparable_plans\": [";
        for (std::size_t i = 0; i < ok.size(); ++i) o << (i ? ", " : "") << json_string(ok[i]->label);
        o << "], \"lowest_comparable_cost_plan\": "
          << (best && !tie ? json_string(best->label) : "null")
          << ", \"lowest_comparable_cost_tie\": " << (tie ? "true" : "false") << "}\n";
    }
    o << "}\n";
    return o.str();
}

}  // namespace u01
