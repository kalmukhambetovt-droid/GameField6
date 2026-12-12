#include "Logging.h"
#include <stdexcept>
#include <utility>

LoggingProxy::LoggingProxy(std::ostream& output) : output_(output) {
    setLogger(std::make_unique<ConsoleLogger>(output_));
}

void LoggingProxy::log(const LogEvent& event) {
    if (enabled()) write(formatter_->format(event));
}

void LoggingProxy::write(const std::string& line) {
    currentLogger_->write(line);
}

void LoggingProxy::setLogger(std::unique_ptr<ILogger> logger) {
    if (!logger) throw std::invalid_argument("Не задан получатель журнала");
    logger->setFormatter(formatter_);
    currentLogger_ = std::move(logger);
}

void LoggingProxy::setFormatter(std::shared_ptr<ILogFormatter> formatter) {
    currentLogger_->setFormatter(formatter);
    formatter_ = std::move(formatter);
}

void LoggingProxy::setLoggerFromString(const std::string& type, const std::string& path) {
    if (type == "console") setLogger(std::make_unique<ConsoleLogger>(output_));
    else if (type == "null") setLogger(std::make_unique<NullLogger>());
    else if (type == "file") setLogger(std::make_unique<FileLogger>(path));
    else throw std::invalid_argument("Неизвестный получатель журнала: " + type);
}

void LoggingProxy::setFormatterFromString(const std::string& type) {
    setFormatter(createFormatter(type));
}
