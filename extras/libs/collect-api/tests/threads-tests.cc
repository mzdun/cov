// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <queue.hh>
#include <stop_token>
#include <string>
#include <task_watcher.hh>
#include <thread>
#include <thread_pool.hh>
#include <toolkit.hh>
#include <vector>

namespace cov::testing {
	using namespace ::std::literals;

	TEST(mt_queue, push_and_pop) {
		mt_queue<std::string> queue{};
		EXPECT_TRUE(queue.empty());

		std::string const first{"first"};
		queue.push(first);
		queue.push("second"s);
		EXPECT_FALSE(queue.empty());
		EXPECT_EQ(2u, queue.size());

		std::stop_source never{};
		std::string item{};
		EXPECT_TRUE(queue.wait_and_pop(item, never.get_token()));
		EXPECT_EQ("first"s, item);
		EXPECT_TRUE(queue.wait_and_pop(item, never.get_token()));
		EXPECT_EQ("second"s, item);
		EXPECT_TRUE(queue.empty());
	}

	TEST(mt_queue, copy_and_assign) {
		mt_queue<int> queue{};
		queue.push(1);
		queue.push(2);

		mt_queue<int> copy{queue};
		EXPECT_EQ(2u, copy.size());

		mt_queue<int> assigned{};
		assigned.push(10);
		assigned = queue;
		EXPECT_EQ(2u, assigned.size());

		std::stop_source never{};
		int item{};
		ASSERT_TRUE(assigned.wait_and_pop(item, never.get_token()));
		EXPECT_EQ(1, item);
		EXPECT_EQ(2u, queue.size());  // source is untouched
	}

	TEST(mt_queue, stopped_does_not_block) {
		mt_queue<int> queue{};
		std::stop_source stop{};
		stop.request_stop();

		int item{-1};
		EXPECT_FALSE(queue.wait_and_pop(item, stop.get_token()));
		EXPECT_EQ(-1, item);
	}

	TEST(mt_queue, stopped_still_pops) {
		mt_queue<int> queue{};
		queue.push(5);
		std::stop_source stop{};
		stop.request_stop();

		int item{};
		EXPECT_FALSE(queue.wait_and_pop(item, stop.get_token()));
		EXPECT_EQ(5, item);
		EXPECT_TRUE(queue.empty());
	}

	TEST(mt_queue, wakes_waiting_thread) {
		mt_queue<int> queue{};
		std::atomic<int> received{0};
		std::jthread consumer{[&](std::stop_token tok) {
			int item{};
			if (queue.wait_and_pop(item, tok)) received = item;
		}};

		queue.push(42);
		consumer.join();
		EXPECT_EQ(42, received.load());
	}

	TEST(mt_queue, wake_releases_stopped_waiter) {
		mt_queue<int> queue{};
		std::atomic<bool> returned{false};
		std::jthread consumer{[&](std::stop_token tok) {
			int item{};
			queue.wait_and_pop(item, tok);
			returned = true;
		}};

		consumer.request_stop();
		queue.wake();
		consumer.join();
		EXPECT_TRUE(returned.load());
	}

	TEST(thread_pool, runs_all_tasks) {
		static constexpr int task_count = 200;
		std::mutex m{};
		std::condition_variable cv{};
		int done{0};
		std::atomic<int> sum{0};

		{
			thread_pool pool{4};
			for (int index = 1; index <= task_count; ++index) {
				pool.push([&, index] {
					sum += index;
					std::lock_guard lock{m};
					if (++done == task_count) cv.notify_one();
				});
			}

			std::unique_lock lock{m};
			ASSERT_TRUE(cv.wait_for(lock, 30s, [&] { return done == task_count; }));
		}

		EXPECT_EQ(task_count * (task_count + 1) / 2, sum.load());
	}

	TEST(thread_pool, zero_means_one_thread) {
		std::mutex m{};
		std::condition_variable cv{};
		bool done{false};

		thread_pool pool{0};
		pool.push([&] {
			std::lock_guard lock{m};
			done = true;
			cv.notify_one();
		});

		std::unique_lock lock{m};
		ASSERT_TRUE(cv.wait_for(lock, 30s, [&] { return done; }));
	}
}  // namespace cov::testing

namespace cov::app::collect::testing {
	using namespace ::std::literals;

	namespace {
		struct no_coverage : coverage {
			std::unique_ptr<coverage_file> get_file_mt(std::string_view) override { return {}; }
			void handover_mt(std::unique_ptr<coverage_file>&&) override {}
		};
	}  // namespace

	TEST(closure, waits_for_all_tasks) {
		config const cfg{};
		no_coverage cvg{};
		std::atomic<int> sum{0};

		closure state{.cfg = cfg, .cvg = cvg};
		for (int index = 1; index <= 50; ++index) {
			state.push([&, index] {
				// tasks may schedule more tasks
				if (index % 10 == 0) {
					state.push([&] {
						sum += 1000;
						state.task_finished();
					});
				}
				sum += index;
				state.task_finished();
			});
		}

		EXPECT_EQ(0, state.wait());
		EXPECT_EQ(50 * 51 / 2 + 5 * 1000, sum.load());
	}

	TEST(closure, wait_without_tasks) {
		config const cfg{};
		no_coverage cvg{};
		closure state{.cfg = cfg, .cvg = cvg};
		EXPECT_EQ(0, state.wait());
	}

	TEST(closure, first_error_wins) {
		config const cfg{};
		no_coverage cvg{};
		closure state{.cfg = cfg, .cvg = cvg};

		EXPECT_FALSE(state.set_return_code(0));
		EXPECT_EQ(0, state.return_code.load());

		EXPECT_TRUE(state.set_return_code(3));
		EXPECT_TRUE(state.set_return_code(5));
		EXPECT_EQ(3, state.return_code.load());

		// aborted: does not wait for anything
		EXPECT_EQ(3, state.wait());
	}

	TEST(task_watcher, abort_releases_wait) {
		task_watcher watcher{};
		watcher.task_prepared();
		watcher.abort();
		watcher.wait();

		// after abort, the counters are frozen
		watcher.task_prepared();
		watcher.task_finished();
		watcher.wait();
	}

	TEST(task_watcher, finished_without_prepared) {
		task_watcher watcher{};
		watcher.task_finished();  // nothing pending, must not underflow
		watcher.wait();
	}
}  // namespace cov::app::collect::testing
