#include "Logging.h"
#include <chrono>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <stdexcept>
#include <utility>

LogEvent::LogEvent(std::string severity, std::string origin, std::string text)
    : timestamp(getCurrentTimestamp()), level(std::move(severity)), source(std::move(origin)), message(std::move(text)) {
}

std::string LogEvent::getCurrentTimestamp() {
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm utc{};
#ifdef _WIN32
    if (gmtime_s(&utc, &now) != 0) throw std::runtime_error("Не удалось получить время UTC");
#else
    if (!gmtime_r(&now, &utc)) throw std::runtime_error("Не удалось получить время UTC");
#endif
    std::ostringstream out;
    out << std::put_time(&utc, "%Y-%m-%dT%H:%M:%SZ");
    return out.str();
}

void ILogger::setFormatter(std::shared_ptr<ILogFormatter> formatter) {
    if (!formatter) throw std::invalid_argument("Не задан формат журнала");
    formatter_ = std::move(formatter);
}

void ConsoleLogger::log(const LogEvent& event) {
    write(formatter_->format(event));
}

void ConsoleLogger::write(const std::string& line) {
    output_ << line << '\n' << std::flush;
    if (!output_) throw std::ios_base::failure("Ошибка записи в консоль журнала");
}

FileLogger::FileLogger(const std::string& path)
    : file_(std::filesystem::u8path(path), std::ios::binary | std::ios::app) {
    if (!file_.is_open() || !file_) throw std::ios_base::failure("Не удалось открыть файл журнала: " + path);
    file_.exceptions(std::ios::failbit | std::ios::badbit);
}

void FileLogger::log(const LogEvent& event) {
    write(formatter_->format(event));
}

void FileLogger::write(const std::string& line) {
    file_ << line << '\n';
    file_.flush();   // failbit/badbit превращают сбой записи в ios_base::failure
}
