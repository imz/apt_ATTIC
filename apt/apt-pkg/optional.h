#ifndef APT_OPTIONAL_H
#define APT_OPTIONAL_H

#include <stdexcept>
#include <utility>

/*
 * TODO: replace with std::optional when it's available.
 * It should be supported in c++17.
 */
template <typename N>
class optional
{
public:
   optional()
      : m_has_value(false),
        m_value()
   {
   }

   explicit optional(const N &value)
      : m_has_value(true),
        m_value(value)
   {
   }

   optional(const optional &other)
      : m_has_value(other.m_has_value),
        m_value(other.m_value)
   {
   }

   template <typename U>
   optional(const optional<U> &other)
      : m_has_value(false),
        m_value()
   {
      *this = other;
   }

   optional& operator=(const N &value)
   {
      m_value = value;
      m_has_value = true;

      return *this;
   }

   optional& operator=(const optional &other)
   {
      if (this == &other)
         return *this;

      m_value     = other.m_value;
      m_has_value = other.m_has_value;

      return *this;
   }
   
   template <typename U>
   optional& operator=(const optional<U> &other)
   {
      if (this == (const optional *) &other)
         return *this;

      if (other.has_value())
      {
         m_value     = other.value();
         m_has_value = true;
      }
      else
      {
         m_value     = N();
         m_has_value = false;
      }

      return *this;
   }

   explicit operator bool() const
   {
      return has_value();
   }

   N operator *() const
   {
      return value();
   }

   bool has_value() const
   {
      return m_has_value;
   }

   N value() const
   {
      if (!m_has_value)
      {
         throw std::runtime_error("No value is present");
      }

      return m_value;
   }

private:
   bool m_has_value;
   N m_value;
};

#endif /* APT_OPTIONAL_H */
