#pragma once
#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <filesystem>
#include <functional>
#include <vector>

namespace xmn::launcher {
enum class TestStatus { Pass, Fail, Partial, Blocked, NotTested };

struct TestResult {
    QString name;
    TestStatus status = TestStatus::NotTested;
    QString reason;
    double duration_ms = -1;
};

struct SelfTestReport {
    bool valid = false;       // a readable report with at least one test
    QString version, backend;
    bool renderer_initialized = false;
    std::vector<TestResult> tests;
    int count(TestStatus) const;
};
// Never upgrades a result: a missing or unknown status is NotTested and says so.
SelfTestReport parse_self_test(const QByteArray& json);

struct HardwareFact { QString name, value; };
std::vector<HardwareFact> hardware_facts();

struct ToolResult {
    bool started = false, crashed = false;
    int exit_code = -1;
    QString output; // stdout and stderr, last 64 KiB
};
// Runs a program without blocking; done is called once, in the owner's thread, unless the owner is gone.
QPointer<QProcess> run_tool(QObject* owner, const std::filesystem::path& program, const QStringList& arguments, std::function<void(ToolResult)> done);
QString last_lines(const QString& text, int count);
} // namespace xmn::launcher
