#include <brasa_core/name.hpp>
#include <brasa_core/name_table.hpp>

#include <brasa_core/c/name.h>
#include <brasa_core/c/string_view.h>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>

#include <bit>

namespace brasa {
    NameTable::Added NameTable::insert(StringView text) {
        const Name name(text);
        if (name.empty())
            return {.name = name, .status = NameStatus::Existing};

        const auto [stored, inserted] = m_texts.find_or_emplace(name, text, m_texts.allocator());
        if (inserted)
            return {.name = name, .status = NameStatus::Inserted};

        return {.name = name, .status = stored == text ? NameStatus::Existing : NameStatus::Collision};
    }

    StringView NameTable::find(Name name) const noexcept {
        const String* const text = m_texts.find(name);
        return text != nullptr ? text->view() : StringView();
    }

    bool NameTable::erase(Name name) noexcept {
        return m_texts.erase(name);
    }

    void NameTable::clear() noexcept {
        m_texts.clear();
    }
}

brasa_name_t brasa_name(brasa_string_view_t text) {
    return brasa::Name(std::bit_cast<brasa::StringView>(text)).hash();
}
