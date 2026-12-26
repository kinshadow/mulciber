#ifndef MULCIBER_CORE_IO_MODEL_OUTLINE_H_
#define MULCIBER_CORE_IO_MODEL_OUTLINE_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mulciber {

// Where an element is in the text of its file, in bytes. `<a/>` has its contents at the end.
struct TextElement {
  std::size_t start = 0;
  std::size_t content_start = 0;
  std::size_t content_end = 0;
  std::size_t end = 0;

  bool HasContents() const { return content_end < end; }
};

// Where things are in a 3D model part, so that some can be replaced and the rest stays the same to
// the byte.
struct ModelOutline {
  struct Resource : TextElement {
    std::uint32_t id = 0;
    bool is_object = false;
    std::optional<TextElement> components;
  };

  TextElement model;
  TextElement resources;
  std::vector<Resource> resource_list;
  TextElement build;
  std::vector<TextElement> items;
};

// Nothing if the text isn't a model in UTF-8, or has a document type declaration.
std::optional<ModelOutline> OutlineOf(std::string_view text);

// The start of an element, such as `<item objectid="1"/>`. Values are as in the file, with what
// XML escapes.
class StartTag {
 public:
  // `text` starts with one that is known to be valid.
  explicit StartTag(std::string_view text);
  StartTag(std::string name, bool is_empty) : name_(std::move(name)), is_empty_(is_empty) {}

  const std::string& name() const { return name_; }
  // Nothing if there is no such attribute.
  std::optional<std::string_view> Get(std::string_view attribute) const;
  // Adds the attribute if there is none.
  void Set(std::string_view attribute, std::string value);
  void Remove(std::string_view attribute);
  void set_empty(bool is_empty) { is_empty_ = is_empty; }
  // The prefix that stands for a namespace, or nothing. Empty for the default one.
  std::optional<std::string> PrefixFor(std::string_view name_space) const;

  std::string ToText() const;

 private:
  std::string name_;
  std::vector<std::pair<std::string, std::string>> attributes_;
  bool is_empty_ = false;  // Ends with "/>".
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_IO_MODEL_OUTLINE_H_
