// Task 3, engine: the Java side the game's libraries talk to through JNI.
#include <gtest/gtest.h>

#include <array>
#include <cstring>

#include "engine/jni/Java.h"
#include "engine/jni/Jni.h"
#include "engine/jni/classes/Classes.h"
#include "engine/runtime/Android.h"

namespace rr3::engine::jni {
namespace {

TEST(Signature, ParsesParametersAndResult) {
  auto s = Signature::parse("(ILjava/lang/String;[F[[Ljava/lang/Object;JD)Z");
  EXPECT_EQ(s.parameters, (std::vector<std::string>{"I", "Ljava/lang/String;", "[F",
                                                    "[[Ljava/lang/Object;", "J", "D"}));
  EXPECT_EQ(s.result, "Z");
  EXPECT_TRUE(Signature::parse("()V").parameters.empty());
  EXPECT_EQ(Signature::parse("()V").result, "V");
}

TEST(Java, ObjectsClassesAndStrings) {
  std::vector<std::string> logged;
  Vm vm([&logged](const std::string& text) { logged.push_back(text); });
  installLanguage(vm);
  auto cls = vm.classHandle("com/example/Thing");
  EXPECT_EQ(vm.classHandle("com/example/Thing"), cls) << "one handle per class";
  EXPECT_EQ(vm.className(cls), "com/example/Thing");
  auto text = vm.string("héllo");
  EXPECT_EQ(vm.text(text), "héllo");
  vm.superclass("com/example/Thing", "com/example/Base");
  auto thing = vm.make({"com/example/Thing", {}, {}});
  EXPECT_TRUE(vm.isInstance(thing, "com/example/Base"));
  EXPECT_TRUE(vm.isInstance(thing, "java/lang/Object"));
  EXPECT_FALSE(vm.isInstance(thing, "com/example/Other"));

  const auto* loadClass =
      vm.find("java/lang/ClassLoader", "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
  ASSERT_NE(loadClass, nullptr);
  std::array<Value, 1> name{Value::handle(vm.string("com.example.Thing"))};
  EXPECT_EQ((*loadClass)(vm, 0, name).bits, cls) << "dots become slashes";

  vm.unknown("com/example/Thing", "missing", "()V");
  vm.unknown("com/example/Thing", "missing", "()V");
  EXPECT_EQ(logged.size(), 1U) << "a missing method is reported once";
}

TEST(Jni, TheTablesPointToTheRuntime) {
  auto memory = platform::memory();
  auto files = platform::files();
  AndroidPaths paths{
      {std::filesystem::temp_directory_path(), std::filesystem::temp_directory_path(), {}, {}, {}}};
  auto runtime =
      androidRuntime(*memory, *files, paths, [](int, const std::string&, const std::string&) {});
  Vm vm([](const std::string&) {});
  Jni jni(*runtime, *memory, vm);

  std::uint64_t envTable = 0;
  std::memcpy(&envTable, reinterpret_cast<const void*>(jni.env()), 8);  // NOLINT
  std::uint64_t findClass = 0;
  std::memcpy(&findClass, reinterpret_cast<const void*>(envTable + 6 * 8), 8);  // NOLINT
  EXPECT_EQ(findClass, runtime->resolve("JNI.FindClass"));
  std::uint64_t vmTable = 0;
  std::memcpy(&vmTable, reinterpret_cast<const void*>(jni.javaVm()), 8);  // NOLINT
  std::uint64_t getEnv = 0;
  std::memcpy(&getEnv, reinterpret_cast<const void*>(vmTable + 6 * 8), 8);  // NOLINT
  EXPECT_EQ(getEnv, runtime->resolve("JNI.VM.GetEnv"));
}

}  // namespace
}  // namespace rr3::engine::jni

namespace rr3::engine::jni {
namespace {

TEST(GameText, TheKeyboardTypesIntoTheGamesTextField) {
  Vm vm([](const std::string&) {});
  installLanguage(vm);
  installGame(vm, Device{});
  const auto* show = vm.find("com/firemint/realracing/MainActivity", "showKeyboardInput", "");
  ASSERT_NE(show, nullptr);
  std::array<Value, 6> field{Value::of(77), Value::of(5), Value::of(1), Value::of(1), Value::of(0),
                             Value::handle(vm.string("ab"))};
  (*show)(vm, 0, field);
  EXPECT_TRUE(textFieldOpen());
  EXPECT_EQ(takeTextInputChange(), std::optional(true)) << "the window starts its text input";

  auto typed = editTextField(TextEdit::Type, "c-d!e");
  ASSERT_TRUE(typed.has_value());
  EXPECT_EQ(typed->text, "abCDE") << "typed text: upper case, letters and digits, 5 at most";
  EXPECT_EQ(typed->field, 77);
  EXPECT_FALSE(editTextField(TextEdit::Type, "x").has_value()) << "the field is full";
  EXPECT_EQ(editTextField(TextEdit::Erase)->text, "abCD");

  auto cancelled = editTextField(TextEdit::Cancel);
  ASSERT_TRUE(cancelled.has_value());
  EXPECT_TRUE(cancelled->done);
  EXPECT_EQ(cancelled->text, "ab") << "Escape gives the field back its first text";
  EXPECT_FALSE(textFieldOpen());
  EXPECT_EQ(takeTextInputChange(), std::optional(false));
}

}  // namespace
}  // namespace rr3::engine::jni

namespace rr3::engine::jni {
namespace {

TEST(Driver, TheGameSeesTheCareersDriver) {
  Vm vm([](const std::string&) {});
  installLanguage(vm);
  installCloudCell(vm, {"uid", "Dhiya K", "uid", {0x89, 'P', 'N', 'G'}, {}});
  const std::string gp = "com/firemonkeys/cloudcellapi/GooglePlayWorker";
  const auto* valid = vm.find(gp, "GetSessionValid", "");
  const auto* name = vm.find(gp, "GetGooglePlayName", "");
  const auto* changed = vm.find(gp, "GetSessionChanged", "");
  ASSERT_NE(valid, nullptr);
  ASSERT_NE(name, nullptr);
  ASSERT_NE(changed, nullptr);
  EXPECT_EQ((*valid)(vm, 0, {}).asInt(), 1);
  EXPECT_EQ(vm.text((*name)(vm, 0, {}).bits), "Dhiya K");
  EXPECT_EQ((*changed)(vm, 0, {}).asInt(), 1) << "the game reads the player once";
  EXPECT_EQ((*changed)(vm, 0, {}).asInt(), 0);
  const auto* facebook = vm.find("com/firemonkeys/cloudcellapi/FacebookWorker", "GetSessionValid", "");
  ASSERT_NE(facebook, nullptr);
  EXPECT_EQ((*facebook)(vm, 0, {}).asInt(), 1) << "a picture shows through the game's avatar";
}

TEST(Driver, NoDriverIsAGuest) {
  Vm vm([](const std::string&) {});
  installLanguage(vm);
  installCloudCell(vm, {"uid", "", "uid", {}, {}});
  const auto* valid = vm.find("com/firemonkeys/cloudcellapi/GooglePlayWorker", "GetSessionValid", "");
  ASSERT_NE(valid, nullptr);
  EXPECT_EQ((*valid)(vm, 0, {}).asInt(), 0);
}

}  // namespace
}  // namespace rr3::engine::jni
