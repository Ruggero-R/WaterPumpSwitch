#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

static std::string readFile(const std::string& path)
{
    std::ifstream input(path);
    std::stringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

static bool containsAll(const std::string& text,
                        const std::vector<std::string>& required,
                        const std::string& path)
{
    bool passed = true;
    for (const std::string& marker : required)
    {
        if (text.find(marker) == std::string::npos)
        {
            std::cerr << "Missing required text in " << path << ": " << marker << '\n';
            passed = false;
        }
    }
    return passed;
}

int main(int argc, char** argv)
{
    if (argc != 2)
    {
        std::cerr << "usage: documentation_tests <repository-root>\n";
        return 1;
    }

    const std::string root = argv[1];
    const std::string procedurePath = root + "/docs/owner-operating-procedure.md";
    const std::string recordPath = root + "/docs/commissioning-record.md";
    const std::string procedure = readFile(procedurePath);
    const std::string record = readFile(recordPath);

    bool passed = true;
    passed &= containsAll(procedure,
        {
            "Normal use",
            "Protective isolation",
            "Maintenance bypass",
            "Stale status",
            "Fault response"
        },
        procedurePath);

    passed &= containsAll(record,
        {
            "Commissioning date",
            "Actual equipment",
            "Actual terminals",
            "Photographs",
            "Safety checklist results",
            "Professional discussion",
            "Available measurements",
            "Open risks",
            "Relay-command ON observation",
            "Relay-command OFF observation",
            "Pump-operation confirmation",
            "No safety check is passed",
            "not a signed professional certification or proof of legal compliance"
        },
        recordPath);

    return passed ? 0 : 1;
}
