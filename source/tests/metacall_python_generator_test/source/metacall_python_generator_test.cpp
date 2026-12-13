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
 * Reproduction for metacall/core#914: calling a Python generator function
 * through MetaCall.
 *
 * This test pins down the CURRENT behaviour so that the fix (an iterator
 * protocol, still being designed) has a baseline to check against:
 *
 *   1. A function that returns a list comes back as an array (control).
 *   2. A generator function comes back as an opaque object instead of
 *      something the caller can iterate in a loader-agnostic way.
 *   3. Calling a generator function never runs its body, so an infinite
 *      generator returns at once. Any fix must keep this property: an
 *      eager conversion to an array would hang here.
 *   4. Round trip: a generator that goes out to C and back into Python is
 *      still the same generator at the same position. Any protocol must
 *      keep the generator as an object instead of converting it.
 *   5. Gap: the generator's methods (__next__, send, close...) cannot be
 *      invoked through the object API, so C or other loaders cannot iterate.
 *
 * When the protocol is implemented, sections 2 and 5 are the parts to update.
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

		/* 2. Bug #914: a generator is returned as an opaque object, not as values */
		{
			metacall_value_t *args[] = {
				metacall_value_create_long(3)
			};

			metacall_value_t *ret = metacallv_s("count_up", args, sizeof(args) / sizeof(args[0]));

			ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)ret);

			/* TODO(#914): update this once the iterator protocol is defined */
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

		/* 5. Gap: the generator's own methods cannot be called through the
		* object API, because they are C-level descriptors (wrapper_descriptor
		* and method_descriptor) that the class introspection does not register */
		{
			metacall_value_t *args[] = {
				metacall_value_create_long(3)
			};

			metacall_value_t *gen = metacallv_s("count_up", args, sizeof(args) / sizeof(args[0]));

			ASSERT_NE((metacall_value_t *)NULL, (metacall_value_t *)gen);
			ASSERT_EQ((enum metacall_value_id)METACALL_OBJECT, (enum metacall_value_id)metacall_value_id(gen));

			/* TODO(#914): this should return 0 once the iterator protocol is in place */
			metacall_value_t *next = metacallv_object(metacall_value_to_object(gen), "__next__", NULL, 0);

			EXPECT_EQ((metacall_value_t *)NULL, (metacall_value_t *)next);

			metacall_value_destroy(args[0]);
			metacall_value_destroy(gen);
		}
	}
#endif /* OPTION_BUILD_LOADERS_PY */

	metacall_destroy();
}
