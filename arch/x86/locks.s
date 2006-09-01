global test_and_set

test_and_set:
	mov eax, [esp + 4]
	mov edx, [esp + 8]
	xchg [edx], eax
	ret
