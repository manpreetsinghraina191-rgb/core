/*
 *	MetaCall Library by Parra Studios
 *	A library for providing a foreign function interface calls.
 *
 *	Copyright (C) 2016 - 2026 Vicente Eduardo Ferrer Garcia <vic798@gmail.com>
 *
 *	Licensed under the Apache License, Version 2.0 (the "License");
 *	you may not use this file except in compliance with the License.
 *	You may obtain a copy of the License at
 *
 *		http://www.apache.org/licenses/LICENSE-2.0
 *
 *	Unless required by applicable law or agreed to in writing, software
 *	distributed under the License is distributed on an "AS IS" BASIS,
 *	WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *	See the License for the specific language governing permissions and
 *	limitations under the License.
 *
 */

/*
 * Calling Python generator functions through MetaCall (metacall/core#914):
 *
 *   1. A function that returns a list comes back as an array (control).
 *   2. A generator function comes back as an object, without conversion.
 *   3. Calling a generator function never runs its body, so an infinite
 *      generator returns at once. Any fix must keep this property: an
 *      eager conversion to an array would hang here.
 *   4. Round trip: a generator that goes out to C and back into Python is
 *      still the same generator at the same position. Any protocol must
 *      keep the generator as an object instead of converting it.
 *   5. Iteration: __next__ is callable through the object API, and the
 *      exhaustion is reported as a StopIteration throwable.
 *   6. A yielded None is not confused with the exhaustion.
 *   7. send and close work through the object API too.
 */

#include <gtest/gtest.h>

#include <metacall/metacall.h>
#include <metacall/metacall_loaders.h>

class metacall_python_generator_test : public testing::Test
{
public:
};

TEST_F(metacall_python_generator_test, DefaultConstructor)
{
	metacall_print_info();

	ASSERT_EQ((int)0, (int)metacall_initialize());

/* Python */
#if defined(OPTION_BUILD_LOADERS_PY)
	{
		static const char buffer[] =
			"import inspect\n"
			"\n"
			"def advance(gen):\n"
			"\treturn next(gen)\n"
			"\n"
			"def resume(gen):\n"
			"\treturn [inspect.isgenerator(gen), next(gen)]\n"
			"\n"
			"def count_up(limit):\n"
			"\tfor i in range(limit):\n"
			"\t\tyield i\n"
			"\n"
			"def count_up_list(limit):\n"
			"\treturn list(range(limit))\n"
			"\n"
			"def yield_none():\n"
			"\tyield None\n"
			"\n"
			"def echo():\n"
			"\tx = None\n"
			"\twhile True:\n"
			"\t\tx = yield None if x is None else x * 2\n"
			"\n"
			"def naturals():\n"
			"\ti = 0\n"
			"\twhile True:\n"
			"\t\tyield i\n"
			"\t\ti += 1\n";

		ASSERT_EQ((int)0, (int)metacall_load_from_memory("py", buffer, sizeof(buffer), NULL));

		/* 1. Control: a list is converted into an array with its values */
		{
			metacall_value_t *args[] = {
				metacall_value_create_long(3)
			};

			metacall_value_t *ret = metacallv_s("count_up_list", args, sizeof(args) / sizeof(args[0]));

			ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)ret);
			EXPECT_EQ((enum metacall_value_id)METACALL_ARRAY, (enum metacall_value_id)metacall_value_id(ret));
			ASSERT_EQ((size_t)3, (size_t)metacall_value_count(ret));

			metacall_value_t **array = metacall_value_to_array(ret);

			for (long i = 0; i < 3; ++i)
			{
				EXPECT_EQ((long)i, (long)metacall_value_to_long(array[i]));
			}

			metacall_value_destroy(args[0]);
			metacall_value_destroy(ret);
		}

		/* 2. A generator is returned as an object, it is not converted into values */
		{
			metacall_value_t *args[] = {
				metacall_value_create_long(3)
			};

			metacall_value_t *ret = metacallv_s("count_up", args, sizeof(args) / sizeof(args[0]));

			ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)ret);

			EXPECT_EQ((enum metacall_value_id)METACALL_OBJECT, (enum metacall_value_id)metacall_value_id(ret));
			EXPECT_NE((enum metacall_value_id)METACALL_ARRAY, (enum metacall_value_id)metacall_value_id(ret));

			metacall_value_destroy(args[0]);
			metacall_value_destroy(ret);
		}

		/* 3. Laziness: an infinite generator must return without being consumed */
		{
			metacall_value_t *ret = metacall("naturals");

			ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)ret);
			EXPECT_NE((enum metacall_value_id)METACALL_THROWABLE, (enum metacall_value_id)metacall_value_id(ret));

			metacall_value_destroy(ret);
		}

		/* 4. Round trip: a generator that leaves Python and comes back must be
		* the same generator, keeping its position (no conversion on the way) */
		{
			metacall_value_t *args[] = {
				metacall_value_create_long(3)
			};

			metacall_value_t *gen = metacallv_s("count_up", args, sizeof(args) / sizeof(args[0]));

			ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)gen);
			ASSERT_EQ((enum metacall_value_id)METACALL_OBJECT, (enum metacall_value_id)metacall_value_id(gen));

			/* Advance it once in Python, passing the generator through MetaCall */
			metacall_value_t *advance_args[] = {
				gen
			};

			metacall_value_t *first = metacallv_s("advance", advance_args, sizeof(advance_args) / sizeof(advance_args[0]));

			ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)first);
			ASSERT_EQ((enum metacall_value_id)METACALL_LONG, (enum metacall_value_id)metacall_value_id(first));
			EXPECT_EQ((long)0, (long)metacall_value_to_long(first));

			/* Pass it back to Python: it must still be a generator, resumed at 1 */
			metacall_value_t *resume_args[] = {
				gen
			};

			metacall_value_t *ret = metacallv_s("resume", resume_args, sizeof(resume_args) / sizeof(resume_args[0]));

			ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)ret);
			ASSERT_EQ((enum metacall_value_id)METACALL_ARRAY, (enum metacall_value_id)metacall_value_id(ret));

			metacall_value_t **result = metacall_value_to_array(ret);

			EXPECT_EQ((enum metacall_value_id)METACALL_BOOL, (enum metacall_value_id)metacall_value_id(result[0]));
			EXPECT_EQ((boolean)1, (boolean)metacall_value_to_bool(result[0]));
			EXPECT_EQ((long)1, (long)metacall_value_to_long(result[1]));

			metacall_value_destroy(args[0]);
			metacall_value_destroy(first);
			metacall_value_destroy(gen);
			metacall_value_destroy(ret);
		}

		/* 5. Iteration: the generator's own methods are callable through the object API */
		{
			metacall_value_t *args[] = {
				metacall_value_create_long(3)
			};

			metacall_value_t *gen = metacallv_s("count_up", args, sizeof(args) / sizeof(args[0]));

			ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)gen);

			for (long i = 0; i < 3; ++i)
			{
				metacall_value_t *next = metacallv_object(metacall_value_to_object(gen), "__next__", NULL, 0);

				ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)next);
				ASSERT_EQ((enum metacall_value_id)METACALL_LONG, (enum metacall_value_id)metacall_value_id(next));
				EXPECT_EQ((long)i, (long)metacall_value_to_long(next));

				metacall_value_destroy(next);
			}

			/* Exhaustion is reported as a StopIteration throwable */
			metacall_value_t *end = metacallv_object(metacall_value_to_object(gen), "__next__", NULL, 0);

			ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)end);
			ASSERT_EQ((enum metacall_value_id)METACALL_THROWABLE, (enum metacall_value_id)metacall_value_id(end));

			metacall_error_t ex;

			ASSERT_EQ((int)0, (int)metacall_error_from_value(end, &ex));
			EXPECT_STREQ("StopIteration", ex.label);

			metacall_value_destroy(end);
			metacall_value_destroy(args[0]);
			metacall_value_destroy(gen);
		}

		/* 6. A yielded None is a value, it must not be confused with the exhaustion */
		{
			metacall_value_t *gen = metacall("yield_none");

			ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)gen);

			metacall_value_t *none = metacallv_object(metacall_value_to_object(gen), "__next__", NULL, 0);

			ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)none);
			EXPECT_EQ((enum metacall_value_id)METACALL_NULL, (enum metacall_value_id)metacall_value_id(none));

			metacall_value_t *end = metacallv_object(metacall_value_to_object(gen), "__next__", NULL, 0);

			ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)end);
			EXPECT_EQ((enum metacall_value_id)METACALL_THROWABLE, (enum metacall_value_id)metacall_value_id(end));

			metacall_value_destroy(none);
			metacall_value_destroy(end);
			metacall_value_destroy(gen);
		}

		/* 7. send and close: the value gets into the generator, and closing it ends the iteration */
		{
			metacall_value_t *gen = metacall("echo");

			ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)gen);

			metacall_value_t *first = metacallv_object(metacall_value_to_object(gen), "__next__", NULL, 0);

			ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)first);
			EXPECT_EQ((enum metacall_value_id)METACALL_NULL, (enum metacall_value_id)metacall_value_id(first));

			metacall_value_t *send_args[] = {
				metacall_value_create_long(21)
			};

			metacall_value_t *sent = metacallv_object(metacall_value_to_object(gen), "send", send_args, 1);

			ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)sent);
			ASSERT_EQ((enum metacall_value_id)METACALL_LONG, (enum metacall_value_id)metacall_value_id(sent));
			EXPECT_EQ((long)42, (long)metacall_value_to_long(sent));

			metacall_value_t *closed = metacallv_object(metacall_value_to_object(gen), "close", NULL, 0);

			ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)closed);
			EXPECT_EQ((enum metacall_value_id)METACALL_NULL, (enum metacall_value_id)metacall_value_id(closed));

			metacall_value_t *end = metacallv_object(metacall_value_to_object(gen), "__next__", NULL, 0);

			ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)end);
			EXPECT_EQ((enum metacall_value_id)METACALL_THROWABLE, (enum metacall_value_id)metacall_value_id(end));

			metacall_value_destroy(first);
			metacall_value_destroy(send_args[0]);
			metacall_value_destroy(sent);
			metacall_value_destroy(closed);
			metacall_value_destroy(end);
			metacall_value_destroy(gen);
		}
	}
#endif /* OPTION_BUILD_LOADERS_PY */

	metacall_destroy();
}
