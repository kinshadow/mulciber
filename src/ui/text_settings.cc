#include "text_settings.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "text_outlines.h"

namespace mulciber {

TextSettings::TextSettings(QObject* parent) : QObject(parent) {}

void TextSettings::setDocument(DocumentModel* document) {
  if (document == document_) {
    return;
  }
  if (document_) {
    disconnect(document_, nullptr, this, nullptr);
  }
  document_ = document;
  if (document_) {
    connect(document_, &DocumentModel::primitiveChanged, this, &TextSettings::Refresh);
  }
  emit documentChanged();
  Refresh();
}

void TextSettings::Refresh() {
  auto selected = document_ ? document_->FindSelectedText() : std::nullopt;
  const auto is_same = [this](const DocumentModel::SelectedText& other) {
    return selected_ && selected_->object == other.object && selected_->part == other.part;
  };
  if (!selected || !is_same(*selected)) {
    problem_.clear();
  }
  selected_ = std::move(selected);
  emit changed();
}

const TextShape& TextSettings::shape() const {
  static const TextShape none;
  return selected_ ? *selected_->text : none;
}

QStringList TextSettings::fonts() { return TextFonts(); }

bool TextSettings::isFontMissing() const { return hasText() && !TextFonts().contains(font()); }

void TextSettings::Change(TextShape shape, bool is_typing) {
  if (document_ && hasText()) {
    document_->ChangeText(std::move(shape), is_typing);
  }
}

void TextSettings::ChangeLetters(TextShape shape, bool is_typing) {
  if (!document_ || !hasText()) {
    return;
  }
  const QString missing = MakeOutlines(shape);
  const bool is_done = document_->ChangeText(std::move(shape), is_typing);
  if (!missing.isEmpty()) {
    problem_ = tr("Left out, since no font here has an outline for it: %1").arg(missing);
  } else if (!is_done) {
    problem_ = tr("There is nothing to print. The last text stays.");
  } else {
    problem_.clear();
  }
  emit changed();
}

void TextSettings::setText(const QString& text) {
  constexpr qsizetype kLongest = 1000;
  if (!hasText() || isFontMissing() || text == this->text()) {
    if (!problem_.isEmpty() && text == this->text()) {
      problem_.clear();
      emit changed();
    }
    return;
  }
  TextShape shape = this->shape();
  shape.text = text.left(kLongest).toStdString();
  ChangeLetters(std::move(shape), true);
  if (text.size() > kLongest) {
    problem_ = tr("Text can have up to %1 characters.").arg(kLongest);
    emit changed();
  }
}

void TextSettings::endTyping() {
  if (document_) {
    document_->EndTyping();
  }
}

void TextSettings::setFont(const QString& family) {
  if (family != font() && TextFonts().contains(family)) {
    TextShape shape = this->shape();
    shape.font = family.toStdString();
    ChangeLetters(std::move(shape));
  }
}

void TextSettings::setBold(bool value) {
  if (value != isBold() && !isFontMissing()) {
    TextShape shape = this->shape();
    shape.is_bold = value;
    ChangeLetters(std::move(shape));
  }
}

void TextSettings::setItalic(bool value) {
  if (value != isItalic() && !isFontMissing()) {
    TextShape shape = this->shape();
    shape.is_italic = value;
    ChangeLetters(std::move(shape));
  }
}

bool TextSettings::isOnFace() const {
  return shape().use == TextUse::kRaised || shape().use == TextUse::kCut;
}

bool TextSettings::isOtherWay() const {
  return shape().use == TextUse::kStanding || shape().use == TextUse::kCut;
}

void TextSettings::setOtherWay(bool value) {
  TextShape shape = this->shape();
  if (isOnFace()) {
    shape.use = value ? TextUse::kCut : TextUse::kRaised;
  } else {
    shape.use = value ? TextUse::kStanding : TextUse::kLying;
  }
  Change(std::move(shape));
}

void TextSettings::setAlign(int align) {
  TextShape shape = this->shape();
  shape.align = static_cast<TextAlign>(std::clamp(align, 0, 2));
  Change(std::move(shape));
}

double TextSettings::height() const {
  return selected_ ? shape().height_mm * selected_->up_scale() : 0;
}

void TextSettings::setHeight(double millimeters) {
  if (selected_ && std::isfinite(millimeters)) {
    TextShape shape = this->shape();
    shape.height_mm = millimeters / selected_->up_scale();
    Change(std::move(shape));
  }
}

double TextSettings::depth() const {
  return selected_ ? shape().depth_mm * selected_->depth_scale() : 0;
}

void TextSettings::setDepth(double millimeters) {
  if (selected_ && std::isfinite(millimeters)) {
    TextShape shape = this->shape();
    shape.depth_mm = millimeters / selected_->depth_scale();
    Change(std::move(shape));
  }
}

void TextSettings::setLetterGap(double percent) {
  if (std::isfinite(percent)) {
    TextShape shape = this->shape();
    shape.letter_gap = percent / 100;
    Change(std::move(shape));
  }
}

void TextSettings::setLineDistance(double percent) {
  if (std::isfinite(percent)) {
    TextShape shape = this->shape();
    shape.line_distance = percent / 100;
    Change(std::move(shape));
  }
}

}  // namespace mulciber
