// Independent fixture. It emits a JavaScript subset and compiles a second,
 // simple textual program to a bytecode record understood by its run driver.
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

using Json = nlohmann::json;

int main(int argc,char **argv) try {
  if (argc < 2) return 2;
  const std::string_view operation = argv[1];
  if (operation == "--version") {
    std::cout << "ISEP generator fixture 1\n";
    return 0;
  }
  if (operation == "--generate" && argc == 3) {
    std::ifstream stream(argv[2],std::ios::binary);
    const auto request = Json::parse(stream);
    if (request.at("protocol") != 1 || request.at("project").contains("studioPrivate"))
      return 3;
    const auto message = "Generated project: " + request.at("project").at("name").get<std::string>();
    const bool compiled = request.at("mode") == "compiled";
    const auto entry = compiled ? "main.expr" : "main.js";
    const auto source = compiled ? Json(message).dump() : "console.log(" + Json(message).dump() + ");";
    auto result = Json{{"protocol",1},{"entry",entry},{"files",Json::array({
        {{"name",entry},{"text",source}},{{"name","asset.bin"},{"hex","01027f"}}})}};
    if (compiled) result["artifact"] = "main.bc";
    std::cout << result.dump();
    return 0;
  }
  if (operation == "--build" && argc == 4) {
    std::ifstream source(argv[2],std::ios::binary);
    const auto value = Json::parse(source).get<std::string>();
    std::ofstream binary(argv[3],std::ios::binary);
    binary.put(char(1)); // Opcode 1 writes the following string.
    binary << value;
    return binary ? 0 : 4;
  }
  if (operation == "--run" && argc == 3) {
    std::ifstream input(argv[2],std::ios::binary);
    const std::string code(std::istreambuf_iterator<char>(input),{});
    if (code.empty()) return 5;
    if (code.front() == 1) {
      std::cout << code.substr(1) << '\n';
      return 0;
    }
    if (!code.starts_with("console.log(") || !code.ends_with(");")) return 5;
    std::cout << Json::parse(code.substr(12,code.size()-14)).get<std::string>() << '\n';
    return 0;
  }
  return 2;
} catch (const std::exception &error) {
  std::cerr << error.what() << '\n';
  return 6;
}
