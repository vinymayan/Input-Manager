#pragma once
// Runner mínimo de testes, sem dependências externas.
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace TestFramework {

    struct TestCase {
        std::string name;
        std::function<void()> body;
    };

    inline std::vector<TestCase>& Registry() {
        static std::vector<TestCase> tests;
        return tests;
    }

    inline std::vector<std::string>& CurrentFailures() {
        static std::vector<std::string> failures;
        return failures;
    }

    struct Registrar {
        Registrar(const char* name, std::function<void()> body) {
            Registry().push_back({ name, std::move(body) });
        }
    };

    inline void ReportFailure(const char* file, int line, const std::string& expr) {
        std::ostringstream out;
        out << file << ":" << line << " " << expr;
        CurrentFailures().push_back(out.str());
    }
}

#define TF_CONCAT_INNER(a, b) a##b
#define TF_CONCAT(a, b) TF_CONCAT_INNER(a, b)

#define TEST_CASE(name)                                                        \
    static void TF_CONCAT(tf_test_, __LINE__)();                               \
    static const TestFramework::Registrar TF_CONCAT(tf_reg_, __LINE__)(        \
        name, &TF_CONCAT(tf_test_, __LINE__));                                 \
    static void TF_CONCAT(tf_test_, __LINE__)()

#define CHECK(expr)                                                            \
    do {                                                                       \
        if (!(expr)) {                                                         \
            TestFramework::ReportFailure(__FILE__, __LINE__, #expr);           \
        }                                                                      \
    } while (false)

#define CHECK_EQ(a, b)                                                         \
    do {                                                                       \
        const auto& tf_a = (a);                                                \
        const auto& tf_b = (b);                                                \
        if (!(tf_a == tf_b)) {                                                 \
            std::ostringstream tf_out;                                         \
            tf_out << #a << " == " << #b << " (" << tf_a << " vs " << tf_b     \
                   << ")";                                                     \
            TestFramework::ReportFailure(__FILE__, __LINE__, tf_out.str());    \
        }                                                                      \
    } while (false)
