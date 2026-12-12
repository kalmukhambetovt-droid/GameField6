#pragma once
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

struct LogEvent {
    std::string timestamp;
    std::string level;
    std::string source;
    std::string message;

    LogEvent(std::string severity, std::string origin, std::string text);
    static std::string getCurrentTimestamp();
};

class ILogFormatter {
public:
    virtual ~ILogFormatter() = default;
    virtual std::string format(const LogEvent& event) const = 0;
};

class TextFormatter : public ILogFormatter {
public:
    std::string format(const LogEvent& event) const override;
};

class JsonFormatter : public ILogFormatter {
public:
    std::string format(const LogEvent& event) const override;
};

class CsvFormatter : public ILogFormatter {
public:
    std::string format(const LogEvent& event) const override;
};

std::shared_ptr<ILogFormatter> createFormatter(const std::string& type);

class ILogger {
protected:
    std::shared_ptr<ILogFormatter> formatter_ = std::make_shared<TextFormatter>();
public:
    virtual ~ILogger() = default;
    virtual void log(const LogEvent& event) = 0;
    virtual void setFormatter(std::shared_ptr<ILogFormatter> formatter);
    virtual bool enabled() const { return true; }
    // прокси передаёт получателю уже готовую строку
    virtual void write(const std::string& line) = 0;

    template<class... Parts>
    void record(const std::string& level, const std::string& source, const Parts&... parts) {
        if (!enabled()) return;
        std::ostringstream text;
        (text << ... << parts);
        log(LogEvent(level, source, text.str()));
    }
};

class ConsoleLogger : public ILogger {
private:
    std::ostream& output_;
public:
    explicit ConsoleLogger(std::ostream& output) : output_(output) {}
    void log(const LogEvent& event) override;
    void write(const std::string& line) override;
};

class FileLogger : public ILogger {
private:
    std::ofstream file_;
public:
    explicit FileLogger(const std::string& path);
    ~FileLogger() noexcept override = default;
    FileLogger(const FileLogger&) = delete;
    FileLogger& operator=(const FileLogger&) = delete;
    void log(const LogEvent& event) override;
    void write(const std::string& line) override;
};

class NullLogger : public ILogger {
public:
    bool enabled() const override { return false; }
    void log(const LogEvent&) override {}
    void write(const std::string&) override {}
};

class LoggingProxy : public ILogger {
private:
    std::ostream& output_;
    std::unique_ptr<ILogger> currentLogger_;
public:
    explicit LoggingProxy(std::ostream& output);
    bool enabled() const override { return currentLogger_->enabled(); }
    void write(const std::string& line) override;
    void log(const LogEvent& event) override;
    void setLogger(std::unique_ptr<ILogger> logger);
    void setFormatter(std::shared_ptr<ILogFormatter> formatter) override;
    void setLoggerFromString(const std::string& type, const std::string& path = "");
    void setFormatterFromString(const std::string& type);
};
