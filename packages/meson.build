subdir('backends')

if get_option('sandbox').allowed()
	if get_option('sdl3').allowed() and get_option('nanovg').allowed()
		subdir('sandbox')
	else
		warning('sandbox needs sdl3 && nanovg; skipping sandbox')
	endif
endif