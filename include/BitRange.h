#ifndef __WTR_BITRANGE_H__
#define __WTR_BITRANGE_H__

#include "List.h"
#include <queue>

namespace wtr
{
	template<typename Enum, Enum Null = static_cast<Enum>(0)>
	class BitRange
	{
	public:
		struct Range
		{
			size_t start = 0;
			size_t end = 0;

			Enum bit = Null;
		};

	private:
		using Iterator = typename wtr::List<Range>::Iterator;

	public:
		BitRange() = default;
		~BitRange() = default;

	public:
		void AddRange(const Range& range)
		{
			if (!IsValid(range))
			{
				return;
			}

			Range data = range;
			Iterator itr = m_ranges.begin();

			while (data.start < data.end)
			{
				itr = FindOverlap(itr, data.start);

				// Nothing overlaps what is left of data: it fits entirely into a gap.
				if (itr == m_ranges.end() || itr->start >= data.end)
				{
					m_ranges.Insert(itr, data);
					break;
				}

				// Gap in front of the first overlapping range.
				if (data.start < itr->start)
				{
					Range gap = data;
					gap.end = itr->start;

					m_ranges.Insert(itr, gap);
				}

				const Range origin = *itr;

				Range overlap;
				overlap.start = (origin.start > data.start) ? origin.start : data.start;
				overlap.end = (origin.end < data.end) ? origin.end : data.end;
				overlap.bit = static_cast<Enum>(origin.bit | data.bit);

				if (overlap.bit != origin.bit)
				{
					Apply(itr, overlap);
				}

				data.start = overlap.end;
			}

			MergeRange();
		}

		void RemoveRange(const Range& range)
		{
			if (!IsValid(range))
			{
				return;
			}

			Range data = range;
			Iterator itr = m_ranges.begin();

			while (data.start < data.end)
			{
				itr = FindOverlap(itr, data.start);

				if (itr == m_ranges.end() || itr->start >= data.end)
				{
					break;
				}

				const Range origin = *itr;

				Range overlap;
				overlap.start = (origin.start > data.start) ? origin.start : data.start;
				overlap.end = (origin.end < data.end) ? origin.end : data.end;
				overlap.bit = static_cast<Enum>(origin.bit & ~data.bit);

				if (overlap.bit != origin.bit)
				{
					Apply(itr, overlap);
				}

				data.start = overlap.end;
			}

			ClearRange();
			MergeRange();
		}

		const wtr::List<Range>& GetRanges() const
		{
			return m_ranges;
		}

	private:
		static bool IsValid(const Range& range)
		{
			return range.start < range.end && range.bit != Null;
		}

		Iterator FindOverlap(Iterator from, size_t position)
		{
			while (from != m_ranges.end() && from->end <= position)
			{
				++from;
			}

			return from;
		}

		void Apply(Iterator itr, const Range& overlap)
		{
			const Range origin = *itr;

			itr->start = overlap.start;
			itr->end = overlap.end;
			itr->bit = overlap.bit;

			if (origin.start < overlap.start)
			{
				Range head = origin;
				head.end = overlap.start;
				m_ranges.Insert(itr, head);
			}

			if (origin.end > overlap.end)
			{
				Range tail = origin;
				tail.start = overlap.end;

				Iterator next = itr;
				++next;
				m_ranges.Insert(next, tail);
			}
		}

		void MergeRange()
		{
			if (m_ranges.Empty())
			{
				return;
			}

			Iterator base = m_ranges.begin();
			Iterator next = base;
			++next;

			while (next != m_ranges.end())
			{
				if (base->end == next->start && base->bit == next->bit)
				{
					base->end = next->end;
					next = m_ranges.Erase(next);
				}
				else
				{
					base = next;
					++next;
				}
			}
		}

		void ClearRange()
		{
			Iterator itr = m_ranges.begin();
			while (itr != m_ranges.end())
			{
				if (itr->bit == Null)
				{
					itr = m_ranges.Erase(itr);
				}
				else
				{
					++itr;
				}
			}
		}

	private:
		wtr::List<Range> m_ranges;
	};
}

#endif // __WTR_BITRANGE_H__
