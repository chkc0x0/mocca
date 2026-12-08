#define _POSIX_C_SOURCE 200809L
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#ifndef PATH_MAX
#	define PATH_MAX 4096
#endif

#define DEFAULT_START 0xE000u
#define MAX_CODEPOINT 0xF8FFu

struct Icon
{
	char* Path;
	char* Name;
};

struct IconList
{
	struct Icon* Items;
	size_t Len;
	size_t Cap;
	size_t Conflicts;
};

void usage(const char* prog)
{
	fprintf(stderr, "usage: %s -i ICON_DIR -o FONT_FILE [options]\n\n", prog);
}

void die(const char* message)
{
	fprintf(stderr, "error: %s\n", message);
	exit(EXIT_FAILURE);
}

char* xstrdup(const char* s)
{
	char* copy = strdup(s);
	if (!copy)
	{
		die("out of memory");
	}
	return copy;
}

int hasSvgExtension(const char* name)
{
	size_t n = strlen(name);
	return n >= 4 && strcasecmp(name + n - 4, ".svg") == 0;
}

int compareIcons(const void* a, const void* b)
{
	const struct Icon* ia = a;
	const struct Icon* ib = b;
	return strcmp(ia->Name, ib->Name);
}

void addIcon(struct IconList* list, const char* path, const char* name)
{
	for (size_t i = 0; i < list->Len; ++i)
	{
		if (strcmp(list->Items[i].Name, name) == 0)
		{
			fprintf(
				stderr,
				"note: '%s' skipped, already provided by %s (ignoring %s)\n",
				name,
				list->Items[i].Path,
				path
			);
			list->Conflicts++;
			return;
		}
	}
	if (list->Len == list->Cap)
	{
		size_t new_cap = list->Cap ? list->Cap * 2 : 64;
		struct Icon* new_items =
			realloc(list->Items, new_cap * sizeof(*new_items));
		if (!new_items)
		{
			die("out of memory");
		}
		list->Items = new_items;
		list->Cap = new_cap;
	}
	list->Items[list->Len].Path = xstrdup(path);
	list->Items[list->Len].Name = xstrdup(name);
	list->Len++;
}

void scanDirectory(const char* dirName, struct IconList* list)
{
	DIR* dir = opendir(dirName);
	if (!dir)
	{
		char message[PATH_MAX + 64];
		snprintf(
			message,
			sizeof(message),
			"cannot open input directory '%s': %s",
			dirName,
			strerror(errno)
		);
		die(message);
	}

	struct dirent* entry;
	while ((entry = readdir(dir)) != NULL)
	{
		if (entry->d_name[0] == '.' || !hasSvgExtension(entry->d_name))
		{
			continue;
		}

		char path[PATH_MAX];
		int written =
			snprintf(path, sizeof(path), "%s/%s", dirName, entry->d_name);
		if (written < 0 || (size_t)written >= sizeof(path))
		{
			fprintf(
				stderr,
				"warning: skipping overlong path '%s'\n",
				entry->d_name
			);
			continue;
		}

		struct stat st;
		if (stat(path, &st) != 0 || !S_ISREG(st.st_mode))
		{
			continue;
		}
		addIcon(list, path, entry->d_name);
	}
	closedir(dir);

	qsort(list->Items, list->Len, sizeof(*list->Items), compareIcons);
}

void addInputDirectory(char*** dirs, size_t* len, size_t* cap, const char* dir)
{
	if (*len == *cap)
	{
		size_t new_cap = *cap ? *cap * 2 : 4;
		char** new_dirs = realloc(*dirs, new_cap * sizeof(*new_dirs));
		if (!new_dirs)
		{
			die("out of memory");
		}
		*dirs = new_dirs;
		*cap = new_cap;
	}
	(*dirs)[(*len)++] = xstrdup(dir);
}

void writePythonString(FILE* out, const char* s)
{
	fputc('\'', out);
	for (; *s; ++s)
	{
		if (*s == '\\' || *s == '\'')
		{
			fputc('\\', out);
		}
		if (*s == '\n')
		{
			fputs("\\n", out);
		}
		else if (*s == '\r')
		{
			fputs("\\r", out);
		}
		else if (*s == '\t')
		{
			fputs("\\t", out);
		}
		else
		{
			fputc((unsigned char)*s, out);
		}
	}
	fputc('\'', out);
}

void writeJsonString(FILE* out, const char* s)
{
	fputc('"', out);
	for (; *s; ++s)
	{
		unsigned char c = (unsigned char)*s;
		if (c == '\\' || c == '"')
		{
			fputc('\\', out);
			fputc(c, out);
		}
		else if (c == '\n')
		{
			fputs("\\n", out);
		}
		else if (c == '\r')
		{
			fputs("\\r", out);
		}
		else if (c == '\t')
		{
			fputs("\\t", out);
		}
		else if (c < 0x20)
		{
			fprintf(out, "\\u%04x", c);
		}
		else
		{
			fputc(c, out);
		}
	}
	fputc('"', out);
}

char* defaultMappingPath(const char* fontPath)
{
	size_t n = strlen(fontPath);
	char* result = malloc(n + 6 + 1);
	if (!result)
	{
		die("out of memory");
	}
	strcpy(result, fontPath);
	memcpy(result + n, ".json", 6);
	return result;
}

unsigned parseHexCodepoint(const char* value)
{
	char* end = NULL;
	unsigned long parsed;
	errno = 0;
	parsed = strtoul(value, &end, 16);
	if (errno || !value[0] || !end || *end || parsed > MAX_CODEPOINT)
	{
		die("-s must be a hexadecimal codepoint no greater than F8FF");
	}
	return (unsigned)parsed;
}

void freeIcons(struct IconList* list)
{
	for (size_t i = 0; i < list->Len; ++i)
	{
		free(list->Items[i].Path);
		free(list->Items[i].Name);
	}
	free(list->Items);
}

int main(int argc, char** argv)
{
	char** input_dirs = NULL;
	size_t input_dir_count = 0;
	size_t input_dir_capacity = 0;
	const char* font_path = NULL;
	const char* family = "IconFont";
	const char* fontforge = "fontforge";
	char* mapping_path = NULL;
	unsigned start = DEFAULT_START;
	int mapping_was_explicit = 0;

	int option;
	while ((option = getopt(argc, argv, "i:o:n:s:m:f:h")) != -1)
	{
		switch (option)
		{
		case 'i':
			addInputDirectory(
				&input_dirs,
				&input_dir_count,
				&input_dir_capacity,
				optarg
			);
			break;
		case 'o':
			font_path = optarg;
			break;
		case 'n':
			family = optarg;
			break;
		case 's':
			start = parseHexCodepoint(optarg);
			break;
		case 'm':
			mapping_path = xstrdup(optarg);
			mapping_was_explicit = 1;
			break;
		case 'f':
			fontforge = optarg;
			break;
		case 'h':
			usage(argv[0]);
			return EXIT_SUCCESS;
		default:
			usage(argv[0]);
			return EXIT_FAILURE;
		}
	}

	if (input_dir_count == 0 || !font_path)
	{
		usage(argv[0]);
		return EXIT_FAILURE;
	}
	if (!mapping_was_explicit)
	{
		mapping_path = defaultMappingPath(font_path);
	}

	struct IconList icons = {0};
	for (size_t i = 0; i < input_dir_count; ++i)
	{
		scanDirectory(input_dirs[i], &icons);
		free(input_dirs[i]);
	}
	free(input_dirs);

	if (icons.Conflicts > 0)
	{
		fprintf(
			stderr,
			"note: %zu icon%s from later directories skipped (earlier -i takes "
			"priority)\n",
			icons.Conflicts,
			icons.Conflicts == 1 ? "" : "s"
		);
	}

	if (icons.Len == 0)
	{
		die("no SVG files found in input directory");
	}
	if ((uint64_t)start + icons.Len - 1 > MAX_CODEPOINT)
	{
		freeIcons(&icons);
		die("not enough Private Use Area codepoints for all icons");
	}

	char script_template[] = "/tmp/tabler2font-XXXXXX";
	int fd = mkstemp(script_template);
	if (fd < 0)
	{
		die("could not create temporary FontForge script");
	}
	FILE* script = fdopen(fd, "w");
	if (!script)
	{
		die("could not open temporary FontForge script");
	}

	fprintf(
		script,
		"import fontforge\n"
		"font = fontforge.font()\n"
		"font.fontname = "
	);
	writePythonString(script, family);
	fprintf(script, "\nfont.familyname = ");
	writePythonString(script, family);
	fprintf(script, "\nfont.fullname = ");
	writePythonString(script, family);
	fprintf(
		script,
		"\nfont.weight = 'Regular'\n"
		"font.encoding = 'UnicodeFull'\n"
		"font.em = 1000\n"
		"font.ascent = 800\n"
		"font.descent = 200\n"
	);

	for (size_t i = 0; i < icons.Len; ++i)
	{
		unsigned codepoint = start + (unsigned)i;
		fprintf(script, "g = font.createChar(0x%X, ", codepoint);
		writePythonString(script, icons.Items[i].Name);
		fprintf(
			script,
			")\n"
			"g.importOutlines("
		);
		writePythonString(script, icons.Items[i].Path);
		fprintf(
			script,
			")\n"
			"g.width = 1000\n"
		);
	}

	fprintf(script, "font.generate(");
	writePythonString(script, font_path);
	fprintf(script, ")\n");
	if (fclose(script) != 0)
	{
		die("could not write temporary FontForge script");
	}

	char command[PATH_MAX * 2 + 64];
	int command_len = snprintf(
		command,
		sizeof(command),
		"%s -script %s",
		fontforge,
		script_template
	);
	if (command_len < 0 || (size_t)command_len >= sizeof(command))
	{
		die("FontForge command is too long");
	}
	fprintf(stderr, "Generating %zu glyphs into %s...\n", icons.Len, font_path);
	int status = system(command);
	unlink(script_template);
	if (status != 0)
	{
		free(mapping_path);
		freeIcons(&icons);
		fprintf(stderr, "error: FontForge failed with status %d\n", status);
		return EXIT_FAILURE;
	}

	FILE* mapping = fopen(mapping_path, "w");
	if (!mapping)
	{
		fprintf(
			stderr,
			"warning: font created, but mapping '%s' could not be written: "
			"%s\n",
			mapping_path,
			strerror(errno)
		);
	}
	else
	{
		fprintf(mapping, "{\n  \"font\": ");
		writeJsonString(mapping, font_path);
		fprintf(mapping, ",\n  \"family\": ");
		writeJsonString(mapping, family);
		fprintf(mapping, ",\n  \"icons\": {\n");
		for (size_t i = 0; i < icons.Len; ++i)
		{
			unsigned codepoint = start + (unsigned)i;
			fprintf(mapping, "    ");
			writeJsonString(mapping, icons.Items[i].Name);
			fprintf(mapping, ": {\"codepoint\": %u, \"hex\": ", codepoint);
			char hex[32];
			snprintf(hex, sizeof(hex), "U+%04X", codepoint);
			writeJsonString(mapping, hex);
			fprintf(mapping, "}");
			if (i + 1 != icons.Len)
			{
				fputc(',', mapping);
			}
			fputc('\n', mapping);
		}
		fprintf(mapping, "  }\n}\n");
		fclose(mapping);
		fprintf(stderr, "Wrote mapping to %s\n", mapping_path);
	}

	free(mapping_path);
	freeIcons(&icons);
	return EXIT_SUCCESS;
}
