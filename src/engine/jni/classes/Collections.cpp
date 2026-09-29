// java.util collections and the boxed numbers, as far as the game and the SDKs pass them: maps
// (entries kept in insertion order), lists, sets and their iterators, Integer, Long, Boolean,
// Double, Float. Keys that are strings are equal by their text, other objects by identity.
#include <algorithm>
#include <utility>
#include <vector>

#include "engine/jni/classes/Classes.h"

namespace rr3::engine::jni {
namespace {

using Entries = std::vector<std::pair<Handle, Handle>>;
using Items = std::vector<Handle>;

constexpr const char* kMap = "java/util/Map";
constexpr const char* kCollection = "java/util/Collection";
constexpr const char* kEntry = "java/util/Map$Entry";
constexpr const char* kIterator = "java/util/Iterator";

Entries* entries(Vm& vm, Handle self) {
  auto* o = vm.object(self);
  if (o == nullptr) return nullptr;
  if (std::holds_alternative<std::monostate>(o->data)) o->data = Entries{};
  return std::get_if<Entries>(&o->data);
}

Items* items(Vm& vm, Handle self) {
  auto* o = vm.object(self);
  if (o == nullptr) return nullptr;
  if (std::holds_alternative<std::monostate>(o->data)) o->data = Items{};
  return std::get_if<Items>(&o->data);
}

Value list(Vm& vm, const std::string& className, Items values) {
  return Value::handle(vm.make({className, std::move(values), {}}));
}

Value boolean(bool value) { return Value::of(value ? 1 : 0); }

}  // namespace

bool sameKey(Vm& vm, Handle a, Handle b) {
  if (a == b) return true;
  if (a == 0 || b == 0) return false;
  auto ta = vm.text(a);
  auto tb = vm.text(b);
  if (ta && tb) return *ta == *tb;
  auto* oa = vm.object(a);
  auto* ob = vm.object(b);
  if (oa == nullptr || ob == nullptr || oa->className != ob->className) return false;
  auto va = oa->fields.find("value");
  auto vb = ob->fields.find("value");
  return va != oa->fields.end() && vb != ob->fields.end() && va->second.bits == vb->second.bits;
}

Handle makeMap(Vm& vm, const std::vector<std::pair<std::string, std::string>>& values) {
  Entries out;
  out.reserve(values.size());
  for (const auto& [key, value] : values) out.emplace_back(vm.string(key), vm.string(value));
  return vm.make({"java/util/HashMap", std::move(out), {}});
}

Handle makeList(Vm& vm, std::vector<Handle> values) {
  return vm.make({"java/util/ArrayList", std::move(values), {}});
}

void installCollections(Vm& vm) {
  for (const char* map : {"java/util/HashMap", "java/util/LinkedHashMap", "java/util/TreeMap",
                          "java/util/concurrent/ConcurrentHashMap", "java/util/Hashtable"}) {
    vm.superclass(map, kMap);
    vm.method(map, "<init>", "", [](Vm& vm, Handle self, std::span<const Value>) {
      entries(vm, self);
      return Value{};
    });
  }
  vm.method(kMap, "put", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    auto* e = entries(vm, self);
    if (e == nullptr || a.size() < 2) return Value{};
    for (auto& [key, value] : *e) {
      if (sameKey(vm, key, a[0].bits)) return Value::handle(std::exchange(value, a[1].bits));
    }
    e->emplace_back(a[0].bits, a[1].bits);
    return Value{};
  });
  vm.method(kMap, "get", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    auto* e = entries(vm, self);
    if (e != nullptr && !a.empty()) {
      for (const auto& [key, value] : *e) {
        if (sameKey(vm, key, a[0].bits)) return Value::handle(value);
      }
    }
    return Value{};
  });
  vm.method(kMap, "containsKey", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    auto* e = entries(vm, self);
    return boolean(e != nullptr && !a.empty() &&
                   std::any_of(e->begin(), e->end(),
                               [&](const auto& p) { return sameKey(vm, p.first, a[0].bits); }));
  });
  vm.method(kMap, "remove", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    auto* e = entries(vm, self);
    if (e == nullptr || a.empty()) return Value{};
    for (auto it = e->begin(); it != e->end(); ++it) {
      if (sameKey(vm, it->first, a[0].bits)) {
        auto value = it->second;
        e->erase(it);
        return Value::handle(value);
      }
    }
    return Value{};
  });
  vm.method(kMap, "size", "", [](Vm& vm, Handle self, std::span<const Value>) {
    auto* e = entries(vm, self);
    return Value::of(e == nullptr ? 0 : static_cast<std::int64_t>(e->size()));
  });
  vm.method(kMap, "isEmpty", "", [](Vm& vm, Handle self, std::span<const Value>) {
    auto* e = entries(vm, self);
    return boolean(e == nullptr || e->empty());
  });
  vm.method(kMap, "clear", "", [](Vm& vm, Handle self, std::span<const Value>) {
    if (auto* e = entries(vm, self)) e->clear();
    return Value{};
  });
  vm.method(kMap, "keySet", "", [](Vm& vm, Handle self, std::span<const Value>) {
    Items out;
    if (auto* e = entries(vm, self)) {
      for (const auto& entry : *e) out.push_back(entry.first);
    }
    return list(vm, "java/util/HashSet", std::move(out));
  });
  vm.method(kMap, "values", "", [](Vm& vm, Handle self, std::span<const Value>) {
    Items out;
    if (auto* e = entries(vm, self)) {
      for (const auto& entry : *e) out.push_back(entry.second);
    }
    return list(vm, "java/util/ArrayList", std::move(out));
  });
  vm.method(kMap, "entrySet", "", [](Vm& vm, Handle self, std::span<const Value>) {
    Items out;
    if (auto* e = entries(vm, self)) {
      auto copy = *e;  // made objects may move the map's storage
      for (const auto& [key, value] : copy) out.push_back(vm.make({kEntry, Items{key, value}, {}}));
    }
    return list(vm, "java/util/HashSet", std::move(out));
  });
  vm.method(kEntry, "getKey", "", [](Vm& vm, Handle self, std::span<const Value>) {
    auto* i = items(vm, self);
    return Value::handle(i != nullptr && !i->empty() ? (*i)[0] : 0);
  });
  vm.method(kEntry, "getValue", "", [](Vm& vm, Handle self, std::span<const Value>) {
    auto* i = items(vm, self);
    return Value::handle(i != nullptr && i->size() > 1 ? (*i)[1] : 0);
  });

  vm.superclass("java/util/List", kCollection);
  vm.superclass("java/util/Set", kCollection);
  for (const auto& [concrete, kind] : {std::pair{"java/util/ArrayList", "java/util/List"},
                                       {"java/util/LinkedList", "java/util/List"},
                                       {"java/util/Vector", "java/util/List"},
                                       {"java/util/HashSet", "java/util/Set"},
                                       {"java/util/LinkedHashSet", "java/util/Set"},
                                       {"java/util/TreeSet", "java/util/Set"}}) {
    vm.superclass(concrete, kind);
    vm.method(concrete, "<init>", "", [](Vm& vm, Handle self, std::span<const Value>) {
      items(vm, self);
      return Value{};
    });
  }
  vm.method(kCollection, "size", "", [](Vm& vm, Handle self, std::span<const Value>) {
    auto* i = items(vm, self);
    return Value::of(i == nullptr ? 0 : static_cast<std::int64_t>(i->size()));
  });
  vm.method(kCollection, "isEmpty", "", [](Vm& vm, Handle self, std::span<const Value>) {
    auto* i = items(vm, self);
    return boolean(i == nullptr || i->empty());
  });
  vm.method(kCollection, "get", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    auto* i = items(vm, self);
    if (i == nullptr || a.empty() || a[0].asInt() < 0 ||
        static_cast<std::size_t>(a[0].asInt()) >= i->size()) {
      return Value{};
    }
    return Value::handle((*i)[static_cast<std::size_t>(a[0].asInt())]);
  });
  vm.method(kCollection, "add", "(Ljava/lang/Object;)Z",
            [](Vm& vm, Handle self, std::span<const Value> a) {
              if (auto* i = items(vm, self); i != nullptr && !a.empty()) i->push_back(a[0].bits);
              return boolean(true);
            });
  vm.method(kCollection, "add", "(ILjava/lang/Object;)V",
            [](Vm& vm, Handle self, std::span<const Value> a) {
              if (auto* i = items(vm, self); i != nullptr && a.size() > 1) {
                auto at = std::min(static_cast<std::size_t>(std::max(a[0].asInt(), 0)), i->size());
                i->insert(i->begin() + static_cast<std::ptrdiff_t>(at), a[1].bits);
              }
              return Value{};
            });
  vm.method(kCollection, "contains", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    auto* i = items(vm, self);
    return boolean(i != nullptr && !a.empty() && std::any_of(i->begin(), i->end(), [&](Handle h) {
                     return sameKey(vm, h, a[0].bits);
                   }));
  });
  vm.method(kCollection, "clear", "", [](Vm& vm, Handle self, std::span<const Value>) {
    if (auto* i = items(vm, self)) i->clear();
    return Value{};
  });
  vm.method(kCollection, "toArray", "", [](Vm& vm, Handle self, std::span<const Value>) {
    auto* i = items(vm, self);
    return Value::handle(vm.make({"[Ljava/lang/Object;", i == nullptr ? Items{} : *i, {}}));
  });
  vm.method(kCollection, "iterator", "", [](Vm& vm, Handle self, std::span<const Value>) {
    auto* i = items(vm, self);
    return Value::handle(vm.make({kIterator, i == nullptr ? Items{} : *i, {{"index", Value{}}}}));
  });
  vm.method(kIterator, "hasNext", "", [](Vm& vm, Handle self, std::span<const Value>) {
    auto* o = vm.object(self);
    auto* i = items(vm, self);
    return boolean(o != nullptr && i != nullptr && o->fields["index"].bits < i->size());
  });
  vm.method(kIterator, "next", "", [](Vm& vm, Handle self, std::span<const Value>) {
    auto* o = vm.object(self);
    auto* i = items(vm, self);
    if (o == nullptr || i == nullptr || o->fields["index"].bits >= i->size()) return Value{};
    return Value::handle((*i)[o->fields["index"].bits++]);
  });

  vm.method("java/util/Date", "<init>", "", [](Vm& vm, Handle self, std::span<const Value> a) {
    if (auto* o = vm.object(self)) o->fields["time"] = a.empty() ? Value{} : a[0];
    return Value{};
  });
  vm.method("java/util/Date", "getTime", "", [](Vm& vm, Handle self, std::span<const Value>) {
    auto* o = vm.object(self);
    return o == nullptr ? Value{} : o->fields["time"];
  });

  // boxed numbers keep their value in the "value" field, as the JDK's do
  for (const auto& [box, getters] : std::vector<std::pair<std::string, std::vector<std::string>>>{
           {"java/lang/Integer", {"intValue", "longValue"}},
           {"java/lang/Long", {"longValue", "intValue"}},
           {"java/lang/Boolean", {"booleanValue"}},
           {"java/lang/Double", {"doubleValue"}},
           {"java/lang/Float", {"floatValue"}}}) {
    if (box != "java/lang/Boolean") vm.superclass(box, "java/lang/Number");
    for (const auto& getter : getters) {
      vm.method(box, getter, "", [](Vm& vm, Handle self, std::span<const Value>) {
        auto* o = vm.object(self);
        return o == nullptr ? Value{} : o->fields["value"];
      });
    }
    vm.method(box, "<init>", "", [](Vm& vm, Handle self, std::span<const Value> a) {
      if (auto* o = vm.object(self); o != nullptr && !a.empty()) o->fields["value"] = a[0];
      return Value{};
    });
    vm.method(box, "valueOf", "", [box](Vm& vm, Handle, std::span<const Value> a) {
      return Value::handle(vm.make({box, {}, {{"value", a.empty() ? Value{} : a[0]}}}));
    });
  }
}

}  // namespace rr3::engine::jni
