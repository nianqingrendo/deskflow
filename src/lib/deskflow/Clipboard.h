/*
 * 声明进程内剪贴板，保存多种格式并计算其传输长度。
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2002 Chris Schoeneman
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <cstddef>
#include <mutex>

#include "deskflow/IClipboard.h"

//! Memory buffer clipboard
/*!
This class implements a clipboard that stores data in memory.
*/
class Clipboard : public IClipboard
{
public:
  Clipboard();
  ~Clipboard() override = default;

  //! @name manipulators
  //@{

  /// 完整解析 data 后写入并记录 time。异常或空正文返回 false，分配失败可抛出 std::bad_alloc。
  bool unmarshall(const std::string &data, Time time);

  /// 仅筛选内存副本。含格式头的上限为 maximumBytes，保留有效内容时返回 true。加锁失败可抛出 std::system_error。
  [[nodiscard]] bool prepareForTransfer(std::size_t maximumBytes);

  //@}
  //! @name accessors
  //@{

  //! Marshall clipboard data
  /*!
  Merge this clipboard's data into a single buffer that can be later
  unmarshalled to restore the clipboard and return the buffer.
  */
  std::string marshall() const;

  /// 无参数。返回包含格式头的完整传输字节数，不复制内容或改变打开状态。加锁失败可抛出 std::system_error。
  [[nodiscard]] std::size_t marshalledSize() const;

  //@}

  // IClipboard overrides
  bool empty() final;
  void add(Format, const std::string &data) override;
  bool open(Time) const final;
  void close() const override;
  Time getTime() const override;
  bool has(Format) const override;
  std::string get(Format) const override;

private:
  /// 在已持锁状态下计算完整编码长度。无参数，不抛异常。
  [[nodiscard]] std::size_t encodedSize() const noexcept;
  mutable bool m_open = false;
  mutable std::mutex m_mutex;
  mutable Time m_time;
  bool m_owner = false;
  Time m_timeOwned;
  bool m_added[static_cast<int>(Format::TotalFormats)] = {false, false, false};
  std::string m_data[static_cast<int>(Format::TotalFormats)] = {"", "", ""};
};
