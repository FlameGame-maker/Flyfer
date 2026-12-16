#pragma once
#include "pch.h"
#include <thread>
#include <mutex>
#include <vector>
#include <atomic>
#include <condition_variable>
#include <queue>


class ThreadPool {
public:
	explicit ThreadPool(size_t num_workers = 0) {
		if (num_workers == 0) {
			unsigned hc = std::thread::hardware_concurrency();
			num_workers = hc > 1 ? static_cast<size_t>(hc - 1) : 0;
		}
		m_workers.reserve(num_workers);
		for (size_t i = 0; i < num_workers; ++i) {
			m_workers.emplace_back([this] { worker_loop(); });
		}
	}

	~ThreadPool() {
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			m_stop = true;
		}
		m_cv.notify_all();
		for (auto& w : m_workers) {
			if (w.joinable()) w.join();
		}
	}

	ThreadPool(const ThreadPool&) = delete;
	ThreadPool& operator=(const ThreadPool&) = delete;

	size_t concurrency() const noexcept { return m_workers.size() + 1; }

	template<class Fn>
	void parallelFor(size_t begin, size_t end, Fn&& fn, size_t min_grain = 64) {
		if (end <= begin) return;

		const size_t total = end - begin;
		if (m_workers.empty() || total <= min_grain) {
			fn(begin, end);
			return;
		}

		const size_t max_chunks = std::min(concurrency(), (total + min_grain - 1) / min_grain);
		if (max_chunks <= 1) {
			fn(begin, end);
			return;
		}

		std::atomic<size_t> remaining{ max_chunks - 1 };
		std::mutex done_mutex;
		std::condition_variable done_cv;

		const size_t chunk_size = total / max_chunks;
		const size_t remainder = total % max_chunks;

		size_t cur = begin;
		for (size_t c = 0; c < max_chunks - 1; ++c) {
			const size_t len = chunk_size + (c < remainder ? 1 : 0);
			const size_t c_begin = cur;
			const size_t c_end = cur + len;
			cur = c_end;

			enqueue([&fn, c_begin, c_end, &remaining, &done_mutex, &done_cv] {
				fn(c_begin, c_end);
				if (remaining.fetch_sub(1, std::memory_order_acq_rel) == 1) {
					std::lock_guard<std::mutex> lk(done_mutex);
					done_cv.notify_one();
				}
				});
		}

		fn(cur, end);

		std::unique_lock<std::mutex> lk(done_mutex);
		done_cv.wait(lk, [&remaining] {
			return remaining.load(std::memory_order_acquire) == 0;
			});
	}

	template<class T, class AccessFn, class MergeFn>
	T parallelReduce(size_t begin, size_t end, T init, MergeFn&& merge, AccessFn&& access, size_t min_grain = 256) {
		if (end <= begin) return init;

		const size_t total = end - begin;
		if (m_workers.empty() || total <= min_grain) {
			T acc = init;
			for (size_t i = begin; i < end; ++i) acc = merge(acc, access(i));
			return acc;
		}

		const size_t max_chunks = std::min(concurrency(), (total + min_grain - 1) / min_grain);
		if (max_chunks <= 1) {
			T acc = init;
			for (size_t i = begin; i < end; ++i) acc = merge(acc, access(i));
			return acc;
		}

		std::vector<T> partials(max_chunks, init);
		std::atomic<size_t> remaining{ max_chunks - 1 };
		std::mutex done_mutex;
		std::condition_variable done_cv;

		const size_t chunk_size = total / max_chunks;
		const size_t remainder = total % max_chunks;

		size_t cur = begin;
		for (size_t c = 0; c < max_chunks - 1; ++c) {
			const size_t len = chunk_size + (c < remainder ? 1 : 0);
			const size_t c_begin = cur;
			const size_t c_end = cur + len;
			cur = c_end;

			enqueue([c, c_begin, c_end, init, &partials, &merge, &access, &remaining, &done_mutex, &done_cv] {
				T acc = init;
				for (size_t i = c_begin; i < c_end; ++i) acc = merge(acc, access(i));
				partials[c] = acc;
				if (remaining.fetch_sub(1, std::memory_order_acq_rel) == 1) {
					std::lock_guard<std::mutex> lk(done_mutex);
					done_cv.notify_one();
				}
				});
		}

		{
			T acc = init;
			for (size_t i = cur; i < end; ++i) acc = merge(acc, access(i));
			partials[max_chunks - 1] = acc;
		}

		{
			std::unique_lock<std::mutex> lk(done_mutex);
			done_cv.wait(lk, [&remaining] {
				return remaining.load(std::memory_order_acquire) == 0;
				});
		}

		T total_acc = init;
		for (const T& p : partials) total_acc = merge(total_acc, p);
		return total_acc;
	}

private:
	void enqueue(std::function<void()> task) {
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			m_tasks.push(std::move(task));
		}
		m_cv.notify_one();
	}

	void worker_loop() {
		for (;;) {
			std::function<void()> task;
			{
				std::unique_lock<std::mutex> lock(m_mutex);
				m_cv.wait(lock, [this] { return m_stop || !m_tasks.empty(); });
				if (m_stop && m_tasks.empty()) return;
				task = std::move(m_tasks.front());
				m_tasks.pop();
			}
			task();
		}
	}

	std::vector<std::thread> m_workers;
	std::queue<std::function<void()>> m_tasks;
	std::mutex m_mutex;
	std::condition_variable m_cv;
	bool m_stop = false;
};