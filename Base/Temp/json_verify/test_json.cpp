#include "base/util/json_util.h"

#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "base/file/file_util.h"
#include "base/util/string_util.h"

namespace {

int g_failures = 0;

void Check(const char* name, bool condition) {
	if (!condition) {
		std::printf("FAIL %s\n", name);
		++g_failures;
	}
}

void CheckError(const char* name, bool condition, const std::string& error) {
	if (!condition) {
		std::printf("FAIL %s\n     error: %s\n", name, error.c_str());
		++g_failures;
	}
}

std::string WorkDir() {
	return "json_verify_work";
}

nbase::PathString Work(const wchar_t* name) {
#if defined(OS_WIN)
	return nbase::UTF8ToUTF16(WorkDir()) + L"\\" + name;
#else
	return WorkDir() + "/" + nbase::UTF16ToUTF8(name);
#endif
}

std::string WorkPathUtf8(const wchar_t* name) {
	return nbase::PathToUtf8(Work(name));
}

std::string ReadAll(const nbase::PathString& path) {
	std::string data;
	nbase::ReadFileToString(path, data);
	return data;
}

void WriteAll(const nbase::PathString& path, const std::string& data) {
	nbase::FileHandle file;
	Check("open write fixture", file.Open(path, nbase::FileOpenMode::kWrite));
	if (!file.IsOpen()) {
		return;
	}
	Check("write fixture", file.WriteAll(data.data(), data.size()));
	Check("close fixture", file.Close());
}

void TestParseAllTypes() {
	const std::string text =
	    u8R"({
  "null": null,
  "bool_true": true,
  "bool_false": false,
  "int": -42,
  "int_min": -9223372036854775808,
  "uint": 18446744073709551615,
  "float": 1.25,
  "string": "text \u4e2d\u6587 \ud83d\ude00 \n",
  "array": [1, false, null, "x", {"k": "v"}],
  "object": {"a": 1, "b": [true, false], "empty": {}}
})";
	std::string error;
	nbase::JsonValue root;
	CheckError("parse all types", nbase::JsonParse(text, root, &error), error);
	Check("root object", root.IsObject());
	Check("root size", root.Size() == 10);

	nbase::JsonValue value;
	Check("null field", root.Get("null", &value) && value.IsNull());
	Check("true field",
	      root.Get("bool_true", &value) && value.IsBoolean());
	bool boolean = false;
	Check("true value", value.GetBool(&boolean) && boolean);
	Check("false field",
	      root.Get("bool_false", &value) && value.GetBool(&boolean) &&
	          !boolean);
	Check("int field", root.Get("int", &value) && value.IsInteger());
	int64_t signed_value = 0;
	Check("int value", value.GetInt64(&signed_value) && signed_value == -42);
	Check("int min field",
	      root.Get("int_min", &value) && value.GetInt64(&signed_value) &&
	          signed_value == (std::numeric_limits<int64_t>::min)());
	uint64_t unsigned_value = 0;
	Check("uint field", root.Get("uint", &value) && value.IsUnsigned());
	Check("uint value",
	      value.GetUint64(&unsigned_value) &&
	          unsigned_value == (std::numeric_limits<uint64_t>::max)());
	Check("uint not int64", !value.GetInt64(&signed_value));
	double double_value = 0;
	Check("float field", root.Get("float", &value) && value.IsFloat());
	Check("float value",
	      value.GetDouble(&double_value) && double_value == 1.25);
	Check("string field", root.Get("string", &value) && value.IsString());
	std::string string_value;
	Check("string value",
	      value.GetString(&string_value) &&
	          string_value == u8"text 中文 😀 \n");

	Check("array field", root.Get("array", &value) && value.IsArray());
	Check("array size", value.Size() == 5);
	nbase::JsonValue item;
	Check("array item 0", value.Get(0, &item) &&
	                          item.GetInt64(&signed_value) &&
	                          signed_value == 1);
	Check("array item 1",
	      value.Get(1, &item) && item.IsBoolean());
	Check("array item 2", value.Get(2, &item) && item.IsNull());
	Check("array item 3", value.Get(3, &item) && item.IsString());
	Check("object field", root.Get("object", &value) && value.IsObject());
	Check("object size", value.Size() == 3);
	Check("object key order",
	      value.Keys() ==
	          std::vector<std::string>({"a", "b", "empty"}));
	Check("nested array", value.Get("b", &item) && item.IsArray() &&
	                          item.Size() == 2);

	CheckError("serialize all types",
	           nbase::JsonSerializeFile(root, Work(L"all_types.json"), true, 2,
	                                    false, &error),
	           error);
}

void TestConstructAndMutate() {
	nbase::JsonValue root = nbase::JsonValue::Object();
	Check("new object", root.IsObject() && root.Empty());
	Check("set string", root.Set("name", nbase::JsonValue("value")));
	Check("set int", root.Set("n", nbase::JsonValue(42)));
	Check("set uint",
	      root.Set("u", nbase::JsonValue(
	                        (std::numeric_limits<uint64_t>::max)())));
	Check("set null", root.Set("nil", nbase::JsonValue(nullptr)));
	Check("set bool", root.Set("flag", nbase::JsonValue(true)));

	nbase::JsonValue array = nbase::JsonValue::Array();
	Check("new array", array.IsArray() && array.Empty());
	Check("append 1", array.Append(nbase::JsonValue(1)));
	Check("append 2", array.Append(nbase::JsonValue("two")));
	Check("insert 0", array.Insert(0, nbase::JsonValue(false)));
	Check("insert end", array.Insert(array.Size(), nbase::JsonValue(3.5)));
	Check("array size 4", array.Size() == 4);
	Check("set element", array.Set(1, nbase::JsonValue(99)));
	Check("remove element", array.Remove(2));
	Check("array size 3", array.Size() == 3);
	nbase::JsonValue item;
	Check("array order 1", array.Get(0, &item) && item.IsBoolean());
	Check("array order 2", array.Get(1, &item) && item.IsInteger());
	Check("array order 3", array.Get(2, &item) && item.IsFloat());
	const auto elements = array.Elements();
	Check("elements size", elements.size() == 3);
	Check("elements first", elements.front().IsBoolean());
	Check("set arr", root.Set("arr", array));

	Check("contains name", root.Contains("name"));
	Check("contains missing", !root.Contains("missing"));
	Check("object size 6", root.Size() == 6);
	Check("keys order",
	      root.Keys() == std::vector<std::string>(
	                        {"name", "n", "u", "nil", "flag", "arr"}));
	const auto entries = root.Entries();
	Check("entries size", entries.size() == 6);
	Check("entries first", entries.front().first == "name" &&
	                           entries.front().second.IsString());

	Check("remove key", root.Remove("nil"));
	Check("contains removed", !root.Contains("nil"));
	Check("remove missing", !root.Remove("missing"));
	Check("clear object", root.Clear() && root.IsObject() && root.Empty());

	nbase::JsonValue text("abc");
	Check("string size", text.Size() == 3);
	Check("empty string size", nbase::JsonValue("").Size() == 0);
	Check("clear string", text.Clear() && text.IsString() && text.Empty());
	nbase::JsonValue scalar(1);
	Check("clear scalar false", !scalar.Clear());
	Check("scalar not empty", !scalar.Empty());
	scalar.Reset();
	Check("reset null", scalar.IsNull() && scalar.Empty());

	// 类型不匹配的修改必须失败，而不是隐式改变类型。
	nbase::JsonValue object = nbase::JsonValue::Object();
	Check("object append fails", !object.Append(nbase::JsonValue(1)));
	Check("object get index fails", !object.Get(0, &item));
	Check("object insert fails",
	      !object.Insert(0, nbase::JsonValue(1)));
	Check("array get key fails", !array.Get("x", &item));
	nbase::JsonValue number(1);
	Check("number set key fails",
	      !number.Set("x", nbase::JsonValue(1)));
	Check("number append fails", !number.Append(nbase::JsonValue(1)));
}

void TestNumbersAndRoundTrip() {
	const char* documents[] = {
	    "null",
	    "true",
	    "false",
	    "0",
	    "-1",
	    "9223372036854775807",
	    "-9223372036854775808",
	    "18446744073709551615",
	    "1.5",
	    "-0.0",
	    "1e10",
	    "1.2345678901234567",
	    "[]",
	    "{}",
	    "\"\"",
	};
	for (const char* document : documents) {
		nbase::JsonValue value;
		std::string error;
		CheckError("parse scalar", nbase::JsonParse(document, value, &error),
		           error);
		std::string dumped;
		CheckError("dump scalar", value.Dump(&dumped, false, 0, false, &error),
		           error);
		std::string reparsed_error;
		nbase::JsonValue reparsed;
		CheckError("reparse scalar",
		           nbase::JsonParse(dumped, reparsed, &reparsed_error),
		           reparsed_error);
		Check("scalar roundtrip", value == reparsed);
	}

	nbase::JsonValue value;
	std::string error;
	CheckError("parse uint max",
	           nbase::JsonParse("18446744073709551615", value, &error), error);
	int64_t signed_value = 0;
	uint64_t unsigned_value = 0;
	double double_value = 0;
	Check("uint max type", value.IsUnsigned());
	Check("uint max int64 fails", !value.GetInt64(&signed_value));
	Check("uint max uint64",
	      value.GetUint64(&unsigned_value) &&
	          unsigned_value == (std::numeric_limits<uint64_t>::max)());
	Check("uint max double", value.GetDouble(&double_value) &&
	                             double_value > 1e19);

	CheckError("parse positive int", nbase::JsonParse("42", value, &error),
	           error);
	Check("positive int is integer", value.IsInteger());
	Check("positive int uint64",
	      value.GetUint64(&unsigned_value) && unsigned_value == 42);
	nbase::JsonValue constructed_positive(42);
	Check("number type equality", value == constructed_positive);
	CheckError("parse negative int", nbase::JsonParse("-42", value, &error),
	           error);
	Check("negative int uint64 fails", !value.GetUint64(&unsigned_value));

	Check("construct int64",
	      nbase::JsonValue((std::numeric_limits<int64_t>::min)())
	          .IsInteger());
	Check("construct uint64",
	      nbase::JsonValue((std::numeric_limits<uint64_t>::max)())
	          .IsUnsigned());
	Check("construct long", nbase::JsonValue(static_cast<long>(-7))
	                            .IsInteger());
	Check("construct ulong",
	      nbase::JsonValue(static_cast<unsigned long>(7)).IsUnsigned());
	Check("construct float", nbase::JsonValue(1.5).IsFloat());
	Check("construct float32", nbase::JsonValue(1.5f).IsFloat());
	Check("construct long double", nbase::JsonValue(1.5L).IsFloat());
}

void TestStringsAndDump() {
	nbase::JsonValue value;
	std::string error;
	CheckError("parse escapes",
	           nbase::JsonParse(
	               u8R"("\"\\\/\b\f\n\r\t")", value, &error),
	           error);
	std::string text;
	Check("escape value",
	      value.GetString(&text) && text == "\"\\/\b\f\n\r\t");

	CheckError("parse unicode escapes",
	           nbase::JsonParse(u8R"("\u4e2d\u6587\ud83d\ude00")", value,
	                            &error),
	           error);
	Check("unicode value", value.GetString(&text) && text == u8"中文😀");

	std::string dumped;
	CheckError("dump utf8",
	           value.Dump(&dumped, false, 0, false, &error), error);
	Check("dump utf8 content", dumped == u8"\"中文😀\"");

	std::string ascii;
	CheckError("dump ascii", value.Dump(&ascii, false, 0, true, &error),
	           error);
	Check("dump ascii content",
	      ascii.find("\\u4e2d") != std::string::npos &&
	          ascii.find("\\ud83d") != std::string::npos &&
	          ascii.find("😀") == std::string::npos);
	nbase::JsonValue reparsed;
	CheckError("reparse ascii", nbase::JsonParse(ascii, reparsed, &error),
	           error);
	Check("ascii roundtrip", reparsed == value);

	nbase::JsonValue object = nbase::JsonValue::Object();
	Check("set pretty", object.Set("a", nbase::JsonValue(1)) &&
	                        object.Set("b", nbase::JsonValue("x")));
	std::string pretty;
	CheckError("dump pretty",
	           object.Dump(&pretty, true, 2, false, &error), error);
	Check("pretty newline", pretty.find('\n') != std::string::npos);
	Check("pretty indent", pretty.find("  \"a\"") != std::string::npos);

	std::string invalid = "bad";
	invalid[0] = static_cast<char>(0xFF);
	nbase::JsonValue invalid_value(invalid);
	std::string invalid_dump;
	std::string invalid_error;
	Check("invalid utf8 dump fails",
	      !invalid_value.Dump(&invalid_dump, false, 0, false,
	                          &invalid_error));
	Check("invalid utf8 error", !invalid_error.empty());

	nbase::JsonValue nan(std::numeric_limits<double>::quiet_NaN());
	std::string nan_dump;
	std::string nan_error;
	Check("nan dump fails",
	      !nan.Dump(&nan_dump, false, 0, false, &nan_error));
	Check("nan error", nan_error.find("NaN") != std::string::npos);
	nbase::JsonValue infinity(std::numeric_limits<double>::infinity());
	Check("infinity dump fails",
	      !infinity.Dump(&nan_dump, false, 0, false, &nan_error));
}

void TestInvalidParse() {
	const char* invalid_documents[] = {
	    "",
	    "   ",
	    "{",
	    "[1,]",
	    "{\"a\":}",
	    "\"unterminated",
	    "tru",
	    "01",
	    "1 2",
	    "{\"a\":1}x",
	    "\"\\q\"",
	    "{\"a\" 1}",
	};
	for (const char* document : invalid_documents) {
		nbase::JsonValue value(123);
		std::string error;
		CheckError("invalid parse", !nbase::JsonParse(document, value, &error),
		           error);
		Check("invalid error not empty", !error.empty());
		int64_t number = 0;
		Check("invalid leaves value", value.GetInt64(&number) && number == 123);
	}

	// UTF-8 BOM 可接受；只有 BOM 视为空输入。
	std::string bom = "\xEF\xBB\xBF{\"a\":1}";
	nbase::JsonValue value;
	std::string error;
	CheckError("parse bom", nbase::JsonParse(bom, value, &error), error);
	nbase::JsonValue number;
	Check("bom value", value.Get("a", &number) && number.IsNumber());
	Check("bom only fails",
	      !nbase::JsonParse(std::string("\xEF\xBB\xBF"), value, &error));
	Check("null data fails",
	      !nbase::JsonParse(static_cast<const void*>(nullptr), 0, value,
	                        &error));

	std::string invalid_utf8 = "{\"a\":\"";
	invalid_utf8.push_back(static_cast<char>(0xFF));
	invalid_utf8 += "\"}";
	Check("invalid utf8 parse fails",
	      !nbase::JsonParse(invalid_utf8, value, &error));
	Check("invalid utf8 parse error",
	      error.find("UTF-8") != std::string::npos);
}

void TestFiles() {
	nbase::JsonValue root = nbase::JsonValue::Object();
	Check("file set title", root.Set("title", nbase::JsonValue(u8"测试")));
	Check("file set count", root.Set("count", nbase::JsonValue(3)));
	Check("file set items", root.Set("items", nbase::JsonValue::Array()));
	nbase::JsonValue items;
	Check("file get items", root.Get("items", &items));
	Check("file append 1", items.Append(nbase::JsonValue("一")));
	Check("file append 2", items.Append(nbase::JsonValue("二")));
	Check("file set items", root.Set("items", items));

	std::string error;
	const nbase::PathString path = Work(L"中文.json");
	CheckError("serialize file",
	           nbase::JsonSerializeFile(root, path, true, 2, false, &error),
	           error);
	nbase::JsonValue parsed;
	CheckError("parse file", nbase::JsonParseFile(path, parsed, &error),
	           error);
	Check("file roundtrip", parsed == root);
	Check("file keys", parsed.Keys() ==
	                        std::vector<std::string>({"title", "count",
	                                                  "items"}));

	CheckError("serialize compact",
	           nbase::JsonSerializeFile(root, Work(L"compact.json"), false, 0,
	                                    false, &error),
	           error);
	Check("compact file", ReadAll(Work(L"compact.json")).find('\n') ==
	                          std::string::npos);

	CheckError("serialize ascii file",
	           nbase::JsonSerializeFile(root, Work(L"ascii.json"), false, 0,
	                                    true, &error),
	           error);
	Check("ascii file", ReadAll(Work(L"ascii.json")).find(u8"测试") ==
	                        std::string::npos);

	std::string text = ReadAll(Work(L"compact.json"));
	WriteAll(Work(L"bom.json"), std::string("\xEF\xBB\xBF") + text);
	nbase::JsonValue bom_value;
	CheckError("parse bom file",
	           nbase::JsonParseFile(Work(L"bom.json"), bom_value, &error),
	           error);
	Check("bom file equal", bom_value == root);

	nbase::JsonValue missing;
	Check("missing file fails",
	      !nbase::JsonParseFile(Work(L"missing.json"), missing, &error));
	Check("missing file error", !error.empty());
	Check("empty path serialize fails",
	      !nbase::JsonSerializeFile(root, nbase::PathString(), false, 0, false,
	                                &error));
}

void TestCopyMoveAndEquality() {
	nbase::JsonValue original = nbase::JsonValue::Object();
	Check("copy set", original.Set("a", nbase::JsonValue(1)));
	nbase::JsonValue copy = original;
	Check("copy equal", copy == original);
	Check("copy set a", copy.Set("a", nbase::JsonValue(2)));
	Check("copy independent", copy != original);

	nbase::JsonValue assigned;
	assigned = original;
	Check("assigned equal", assigned == original);

	nbase::JsonValue moved = std::move(copy);
	Check("moved equal", moved != original);
	nbase::JsonValue empty;
	Check("moved-from null", copy.IsNull());
	copy = std::move(empty);
	Check("move assign null", copy.IsNull());

	nbase::JsonValue null_value;
	nbase::JsonValue null_copy = null_value;
	Check("null equal", null_value == null_copy);
	Check("null not int", null_value != nbase::JsonValue(0));
}

void TestOrderAndDuplicates() {
	nbase::JsonValue value;
	std::string error;
	CheckError("parse order",
	           nbase::JsonParse(R"({"z":1,"a":2,"m":3})", value, &error),
	           error);
	Check("order keys",
	      value.Keys() == std::vector<std::string>({"z", "a", "m"}));
	nbase::JsonValue number;
	Check("order z", value.Get("z", &number) && number.IsNumber());

	CheckError("parse duplicates",
	           nbase::JsonParse(R"({"a":1,"a":2})", value, &error), error);
	int64_t duplicate = 0;
	Check("duplicate last wins",
	      value.Get("a", &number) && number.GetInt64(&duplicate) &&
	          duplicate == 2);

	nbase::JsonValue left;
	nbase::JsonValue right;
	Check("parse left order",
	      nbase::JsonParse(R"({"a":1,"b":[2,3]})", left, &error));
	Check("parse right order",
	      nbase::JsonParse(R"({"b":[2,3],"a":1})", right, &error));
	Check("object equality ignores order", left == right);
}

void TestDeepNesting() {
	nbase::JsonValue root("end");
	for (int i = 0; i < 200; ++i) {
		nbase::JsonValue wrapper = nbase::JsonValue::Array();
		Check("deep append", wrapper.Append(root));
		root = std::move(wrapper);
	}
	std::string text;
	std::string error;
	CheckError("deep dump", root.Dump(&text, false, 0, false, &error), error);
	nbase::JsonValue parsed;
	CheckError("deep parse", nbase::JsonParse(text, parsed, &error), error);
	Check("deep roundtrip", parsed == root);
}

}  // namespace

int main() {
	Check("create work dir",
	      nbase::CreateDirectory(nbase::UTF8ToUTF16(WorkDir())));
	TestParseAllTypes();
	TestConstructAndMutate();
	TestNumbersAndRoundTrip();
	TestStringsAndDump();
	TestInvalidParse();
	TestFiles();
	TestCopyMoveAndEquality();
	TestOrderAndDuplicates();
	TestDeepNesting();

	if (g_failures == 0) {
		std::printf("ALL JSON TESTS PASSED\n");
		return 0;
	}
	std::printf("%d JSON TEST(S) FAILED\n", g_failures);
	return 1;
}
