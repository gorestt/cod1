#pragma once
// ============================================================================
// МОДУЛЬ INDIVIDUAL: каркас роута.
// Не содержит математики - только вызовы функций варианта.
//
// Эндпоинты модуля:
//   POST /api/v1.1/works/calc-individual       - генерация (токен обязателен)
//   GET  /api/v1.1/works/history-individual    - история расчетов варианта
//   GET  /api/v1.1/admin/run-tests-individual  - 20 автотестов (admin/owner)
// ============================================================================

#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include "../../lib/httplib.h"
#include "../../database.hpp"
#include "../../json.hpp"
#include "../../routes/auth.hpp"

// ────────────────────────────────────────────────────────────────────────────
// ПОДКЛЮЧИТЕ СВОЙ ВАРИАНТ ЗДЕСЬ (замените одну строку).
// ────────────────────────────────────────────────────────────────────────────
// #include "variant_roi.hpp"
#include "variant_mine.hpp"

namespace Individual {
    using namespace std;
    using namespace httplib;

    // Метка, по которой записи этого варианта отличаются от записей
    // демо-модуля статистики в общей таблице works.
    inline const char* VARIANT_MARK = "%\"multiplier\"%";

    // ────────────────────────────────────────────────────────────────────────
    // Блок автотестов модуля (20 проверок).
    // Каждая проверка - группа, название и результат (true = пройдено).
    // ────────────────────────────────────────────────────────────────────────
    struct TestCase { string group, name; bool ok; };

    inline vector<TestCase> run_variant_tests() {
        using namespace TaskVariant;
        auto near = [](double a, double b) { return fabs(a - b) < 1e-4; };
        auto ok   = [](const string& b) { return validate(parse(b)).empty(); };
        auto bad  = [](const string& b) { return !validate(parse(b)).empty(); };
        // Тело запроса: m, a, c, seed, n, min, max, k
        auto body = [](const string& m, const string& a, const string& c,
                       const string& s, const string& n, const string& lo,
                       const string& hi, const string& k) {
            return "{\"modulus\":" + m + ",\"multiplier\":" + a +
                   ",\"increment\":" + c + ",\"seed\":" + s +
                   ",\"count\":" + n + ",\"min_value\":" + lo +
                   ",\"max_value\":" + hi + ",\"bins\":" + k + "}";
        };

        const string ctrl = body("16", "5", "3", "7", "8", "1", "6", "6");
        Output c  = calculate(parse(ctrl));
        Output c2 = calculate(parse(ctrl));
        Output bad_period = calculate(parse(body("16", "3", "3", "7", "16", "0", "15", "4")));
        Output big  = calculate(parse(body("4294967296", "1664525", "1013904223",
                                           "12345", "1000", "0", "99", "10")));
        Output tiny = calculate(parse(body("2", "1", "1", "0", "4", "0", "1", "2")));
        Output longest = calculate(parse(body("4294967296", "1664525", "1013904223",
                                              "1", "10000", "0", "999", "50")));

        const vector<long long> ctrl_seq = {3, 1, 4, 5, 4, 2, 5, 6};

        return {
            // ── Корректные данные ──
            {"correct", "Control example: sequence = [3,1,4,5,4,2,5,6]",
                vector<long long>(c.sequence.begin(), c.sequence.end()) == ctrl_seq},
            {"correct", "Control example: mean = 3.75, variance = 2.4375",
                near(c.mean, 3.75) && near(c.variance, 2.4375)},
            {"correct", "Control example: chi_square = 1.0 <= 11.0705, uniform",
                near(c.chi_square, 1.0) && near(c.chi_square_critical, 11.0705) && c.uniformity_ok},
            {"correct", "Control example: full period, period = 16",
                c.full_period && c.period == 16},
            {"correct", "Same parameters give the same sequence",
                c.sequence == c2.sequence},
            {"correct", "Hull-Dobell violated (a = 3, m = 16): period = 8",
                !bad_period.full_period && bad_period.period == 8},

            // ── Граничные значения ──
            {"boundary", "modulus = 2 accepted, sequence = [1,0,1,0]",
                ok(body("2", "1", "1", "0", "4", "0", "1", "2")) &&
                tiny.sequence == vector<int64_t>{1, 0, 1, 0}},
            {"boundary", "modulus = 2^32 accepted, period = 4294967296",
                big.full_period && big.period == 4294967296LL && big.uniformity_ok},
            {"boundary", "modulus = 2^32 + 1 rejected",
                bad(body("4294967297", "5", "3", "7", "8", "1", "6", "6"))},
            {"boundary", "count = 10000 accepted, 10000 values generated",
                longest.sequence.size() == 10000},
            {"boundary", "count = 10001 rejected",
                bad(body("16", "5", "3", "7", "10001", "1", "6", "6"))},
            {"boundary", "range = modulus accepted, range = modulus + 1 rejected",
                ok(body("16", "5", "3", "7", "8", "0", "15", "4")) &&
                bad(body("16", "5", "3", "7", "8", "0", "16", "4"))},
            {"boundary", "bins = 50 accepted, bins = 51 rejected",
                ok(body("1024", "5", "3", "7", "100", "1", "100", "50")) &&
                bad(body("1024", "5", "3", "7", "100", "1", "100", "51"))},

            // ── Неверные данные ──
            {"invalid", "multiplier = 0 rejected",
                bad(body("16", "0", "3", "7", "8", "1", "6", "6"))},
            {"invalid", "seed >= modulus rejected",
                bad(body("16", "5", "3", "16", "8", "1", "6", "6"))},
            {"invalid", "increment = 0 and seed = 0 rejected",
                bad(body("16", "5", "0", "0", "8", "1", "6", "6"))},
            {"invalid", "min_value >= max_value rejected",
                bad(body("16", "5", "3", "7", "8", "6", "6", "2"))},
            {"invalid", "Fractional, text and null values rejected",
                bad(body("16", "5", "3", "7.5", "8", "1", "6", "6")) &&
                bad(body("16", "5", "3", "\"7\"", "8", "1", "6", "6")) &&
                bad(body("16", "5", "3", "null", "8", "1", "6", "6"))},

            // ── Неполные данные ──
            {"incomplete", "Missing seed rejected",
                bad("{\"modulus\":16,\"multiplier\":5,\"increment\":3,\"count\":8,"
                    "\"min_value\":1,\"max_value\":6,\"bins\":6}")},
            {"incomplete", "Empty body / empty object rejected",
                bad("") && bad("{}")},
        };
    }

    inline void init_routes(Server& svr) {

        // ─── POST /works/calc-individual ────────────────────────────────────
        svr.Post("/api/v1.1/works/calc-individual", [](const Request& req, Response& res) {
            string role, name;
            int uid = Auth::auth(req, role, name);
            if (!uid) { res.status = 401; return; }

            auto in = TaskVariant::parse(req.body);

            string err = TaskVariant::validate(in);
            if (!err.empty()) {
                // [FIX] неудачная валидация фиксируется в журнале
                // (для счетчика failed_validations), в works не пишется
                write_log("VALIDATION", "calc-individual by " + name + ": " + err);
                JObj o; o.str("error", err);
                res.status = 400;
                res.set_content(o.str(), "application/json");
                return;
            }

            auto out = TaskVariant::calculate(in);
            string result = TaskVariant::to_json(out);

            db_run("INSERT INTO works (user_id,datetime,input_json,result_json) "
                   "VALUES (?,?,?,?);",
                   {to_string(uid), now_iso(), req.body, result});
            res.set_content(result, "application/json");
        });

        // ─── GET /works/history-individual ──────────────────────────────────
        svr.Get("/api/v1.1/works/history-individual", [](const Request& req, Response& res) {
            string role, name;
            int uid = Auth::auth(req, role, name);
            if (!uid) { res.status = 401; return; }

            int limit = MAX_HISTORY_LIMIT;
            if (req.has_param("limit")) {
                // [FIX] отрицательный limit давал всю таблицу
                try { limit = max(1, min(stoi(req.get_param_value("limit")), limit)); }
                catch (...) {}
            }

            // [FIX] только записи этого варианта, параметры через '?'
            JArr arr;
            for (auto& r : db_all(
                "SELECT id,datetime,input_json,result_json FROM works "
                "WHERE user_id=? AND input_json LIKE ? "
                "ORDER BY id DESC LIMIT ?;",
                {to_string(uid), VARIANT_MARK, to_string(limit)})) {
                JObj o;
                o.int_("id", stoll(r[0]));
                o.str("datetime", r[1]);
                o.raw("input", r[2]);
                o.raw("result", r[3]);
                arr.add(o.str());
            }
            res.set_content(arr.str(), "application/json");
        });

        // ─── GET /admin/run-tests-individual ────────────────────────────────
        svr.Get("/api/v1.1/admin/run-tests-individual", [](const Request& req, Response& res) {
            string role, name;
            if (!Auth::auth(req, role, name)) { res.status = 401; return; }
            if (!Auth::admin(role))           { res.status = 403; return; }

            auto tests = run_variant_tests();
            int passed = 0;
            JArr cases;
            for (size_t i = 0; i < tests.size(); ++i) {
                if (tests[i].ok) passed++;
                JObj o;
                o.int_("tc_id", (long long)(i + 1));
                o.str("group", tests[i].group);
                o.str("name", tests[i].name);
                o.str("status", tests[i].ok ? "PASSED" : "FAILED");
                cases.add(o.str());
            }

            int total = (int)tests.size();
            JObj rep;
            rep.str("module", "Pseudo-Random Sequence Generator (LCG)");
            rep.str("status", passed == total ? "success" : "failed");
            rep.int_("total_tests", total);
            rep.int_("passed", passed);
            rep.int_("failed", total - passed);
            rep.raw("test_cases", cases.str());
            res.set_content(rep.str(), "application/json");
        });
    }
}
